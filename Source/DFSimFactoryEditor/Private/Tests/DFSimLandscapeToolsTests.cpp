// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeEdit.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#include "DFSimBakeTerrainCommandlet.h"
#include "DFSimLandscapeTools.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimLandscapeToolsTest, "DFSim.FactoryEditor.LandscapeTools", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
	struct FToolsWorld
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("DFSimLandscapeToolsTest"), GetTransientPackage());
		// A world that is in no world context cannot destroy its actors (and says so)
		FToolsWorld() { GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World); }
		~FToolsWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	// Removes the Landscapes of a world, so that one world serves the cases of the test (a second world made after one is destroyed has the first collected, and its
	// physics subsystems do not survive that in a test)
	void ClearLandscapes(UWorld& World)
	{
		TArray<ALandscapeProxy*> Landscapes;
		for (TActorIterator<ALandscapeProxy> It(&World); It; ++It)
		{
			Landscapes.Add(*It);
		}
		for (ALandscapeProxy* Landscape : Landscapes)
		{
			World.DestroyActor(Landscape);
		}
	}

	DFSimBakeTerrain::FRequest BakeRequest()
	{
		DFSimBakeTerrain::FRequest Request;
		Request.Settings.Width = 32;
		Request.Settings.Depth = 32;
		Request.BlockedLayer = TEXT("Blocked");
		Request.OreLayer = TEXT("Ore");
		return Request;
	}
} // namespace

bool FDFSimLandscapeToolsTest::RunTest(const FString& Parameters)
{
	using namespace DFSimLandscapeTools;

	FToolsWorld Fixture;
	FString Error;

	// A new Landscape is one the bake takes as it is: flat, at level 0, every cell buildable and without ore
	ALandscape* Landscape = CreateLandscape(*Fixture.World, FCreateRequest(), Error);
	if (!TestNotNull(*FString::Printf(TEXT("A Landscape is made (%s)"), *Error), Landscape))
	{
		return false;
	}
	TestTrue(TEXT("A quad is a cell and a step a 128th of a meter"), Landscape->GetActorScale3D().Equals(FVector(100.0, 100.0, 100.0)));
	TestTrue(TEXT("At the origin of the map"), Landscape->GetActorLocation().IsNearlyZero());
	int32 MinX = 0;
	int32 MinY = 0;
	int32 MaxX = -1;
	int32 MaxY = -1;
	TestTrue(TEXT("It has an extent"), Landscape->GetLandscapeInfo() != nullptr && Landscape->GetLandscapeInfo()->GetLandscapeExtent(MinX, MinY, MaxX, MaxY));
	TestTrue(TEXT("That covers the map"), MinX == 0 && MinY == 0 && MaxX >= 32 && MaxY >= 32);

	DFSim::FTerrain Flat;
	TestTrue(*FString::Printf(TEXT("It bakes (%s)"), *Error), DFSimBakeTerrain::BakeWorld(*Fixture.World, BakeRequest(), Flat, Error));
	bool bFlat = Flat.IsValid();
	bool bClear = true;
	for (int32 Y = 0; Y <= 32; ++Y)
	{
		for (int32 X = 0; X <= 32; ++X)
		{
			bFlat = bFlat && Flat.HeightAt(X, Y) == 0;
			bClear = bClear && (X == 32 || Y == 32 || (Flat.KindAt(X, Y) == 0 && Flat.ResourceAt(X, Y) == 0));
		}
	}
	TestTrue(TEXT("Flat at level 0"), bFlat);
	TestTrue(TEXT("With nothing blocked and no ore"), bClear);

	// Sculpting a hill on whole meters and painting a layer are read by the bake: this is what a person does with the Landscape
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	{
		FLandscapeEditDataInterface EditData(Info);
		TArray<uint16> Hill;
		Hill.Init(static_cast<uint16>(32768 + 5 * 128), 3 * 3);
		EditData.SetHeightData(10, 10, 12, 12, Hill.GetData(), 0, true);
		FName Names[] = {FName("Blocked"), FName("Ore")};
		ULandscapeLayerInfoObject* Layer = nullptr;
		for (const FLandscapeInfoLayerSettings& Settings : Info->Layers)
		{
			if (Settings.LayerName == Names[0])
			{
				Layer = Settings.LayerInfoObj;
			}
		}
		if (TestNotNull(TEXT("The Blocked layer is on the Landscape"), Layer))
		{
			TArray<uint8> Weights;
			Weights.Init(255, 2 * 2);
			EditData.SetAlphaData(Layer, 4, 4, 5, 5, Weights.GetData(), 0);
		}
		EditData.Flush();
	}
	DFSim::FTerrain Sculpted;
	TestTrue(*FString::Printf(TEXT("A sculpted Landscape bakes (%s)"), *Error), DFSimBakeTerrain::BakeWorld(*Fixture.World, BakeRequest(), Sculpted, Error));
	TestEqual(TEXT("The hill is 5 meters"), Sculpted.HeightAt(11, 11), 5);
	TestEqual(TEXT("And the ground by it is not"), Sculpted.HeightAt(13, 11), 0);
	TestTrue(TEXT("The painted cell is blocked"), Sculpted.KindAt(4, 4) == static_cast<uint8>(DFSim::EGroundKind::Blocked));
	TestEqual(TEXT("The ore layer is there and empty"), static_cast<int32>(Sculpted.ResourceAt(4, 4)), 0);

	// One Landscape to a map
	TestNull(TEXT("A second Landscape is refused"), CreateLandscape(*Fixture.World, FCreateRequest(), Error));
	TestTrue(TEXT("Saying why"), Error.Contains(TEXT("already has a Landscape")));

	// A map that is not at the origin, not at level 0 and not a meter a cell is covered too
	ClearLandscapes(*Fixture.World);
	FCreateRequest Request;
	Request.OriginX = 1000.0f;
	Request.OriginY = -500.0f;
	Request.CellSize = 50.0f;
	Request.ZeroLevel = 20.0f;
	Request.Width = 20;
	Request.BlockedLayer = TEXT("Wall");
	Request.OreLayer.Reset();
	Landscape = CreateLandscape(*Fixture.World, Request, Error);
	if (TestNotNull(*FString::Printf(TEXT("A moved Landscape is made (%s)"), *Error), Landscape))
	{
		DFSimBakeTerrain::FRequest Bake;
		Bake.Settings.Width = 20;
		Bake.Settings.Depth = 32;
		Bake.Settings.ZeroLevel = 20.0f;
		Bake.OriginX = 1000.0f;
		Bake.OriginY = -500.0f;
		Bake.CellSize = 50.0f;
		Bake.BlockedLayer = TEXT("Wall");
		DFSim::FTerrain Terrain;
		TestTrue(*FString::Printf(TEXT("It bakes with the same values (%s)"), *Error), DFSimBakeTerrain::BakeWorld(*Fixture.World, Bake, Terrain, Error));
		TestEqual(TEXT("At its zero level"), Terrain.HeightAt(0, 0), 0);
		TestEqual(TEXT("To the far corner"), Terrain.HeightAt(20, 32), 0);
	}

	// Things that cannot be made say why
	ClearLandscapes(*Fixture.World);
	Request = FCreateRequest();
	Request.OreLayer = Request.BlockedLayer;
	TestNull(TEXT("Two layers with one name"), CreateLandscape(*Fixture.World, Request, Error));
	Request = FCreateRequest();
	Request.Width = 0;
	TestNull(TEXT("A map with no size"), CreateLandscape(*Fixture.World, Request, Error));
	int32 Count = 0;
	for (TActorIterator<ALandscapeProxy> It(Fixture.World); It; ++It)
	{
		++Count;
	}
	TestEqual(TEXT("And leave no Landscape behind"), Count, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
