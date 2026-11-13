// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "Misc/AutomationTest.h"
#include "RHI.h"
#include "UObject/Package.h"

#include "DFSimBakeTerrainCommandlet.h"
#include "DFSimLandscapeTools.h"
#include "DFSimTerrainPreview.h"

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

// The checking and snapping of heights, on the world of the test (a world made after another is destroyed is fragile in a test, so the cases share one)
bool RunHeightCases(FAutomationTestBase& Test, UWorld& World)
{
	using namespace DFSimLandscapeTools;

	FString Error;
	TArray<DFSimTerrain::FHeightProblem> Problems;
	ClearLandscapes(World);
	Test.TestFalse(TEXT("A world with no Landscape cannot be checked"), CheckHeights(World, BakeRequest(), Problems, Error));
	Test.TestTrue(TEXT("Saying so"), Error.Contains(TEXT("no Landscape")));
	ALandscape* Landscape = CreateLandscape(World, FCreateRequest(), Error);
	if (!Test.TestNotNull(*FString::Printf(TEXT("A Landscape (%s)"), *Error), Landscape))
	{
		return false;
	}
	Test.TestTrue(TEXT("A new one has nothing to fix"), CheckHeights(World, BakeRequest(), Problems, Error) && Problems.IsEmpty());
	int32 Moved = -1;
	Test.TestTrue(TEXT("Snapping it moves nothing"), SnapHeights(World, BakeRequest(), Moved, Error) && Moved == 0);

	// A hill on whole meters, with points left off them and under zero (the build height is 1000 meters, which this Landscape, 256 up from its actor, cannot reach)
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	const auto Set = [Landscape, Info](int32 X, int32 Y, float Meters) {
		// With rendering, edits are made in the first edit layer, as an artist makes them, so that composing the layers keeps them; without it nothing composes and the
		// edit goes straight into the heightmap
		TOptional<FScopedSetLandscapeEditingLayer> Scope;
		if (!GUsingNullRHI)
		{
			Scope.Emplace(Landscape, Landscape->GetEditLayerConst(0)->GetGuid());
		}
		FLandscapeEditDataInterface EditData(Info);
		const uint16 Value = LandscapeDataAccess::GetTexHeight(Meters);
		EditData.SetHeightData(X, Y, X, Y, &Value, 0, true);
		EditData.Flush();
	};
	Set(3, 2, 5.0f);
	Set(4, 2, 2.4f);
	Set(5, 2, 2.6f);
	Set(6, 2, -1.0f);
	Set(32, 32, 0.04f);
	DFSimBakeTerrain::FRequest Request = BakeRequest();
	Test.TestTrue(*FString::Printf(TEXT("Checks (%s)"), *Error), CheckHeights(World, Request, Problems, Error));
	// 5 m is whole, and 0.04 is within the tolerance
	if (Test.TestEqual(TEXT("Three points are wrong"), Problems.Num(), 3))
	{
		Test.TestTrue(TEXT("2.4 is not whole and goes to 2"), Problems[0].X == 4 && Problems[0].Y == 2 && Problems[0].Kind == DFSimTerrain::EHeightProblem::NotWhole && Problems[0].Level == 2);
		Test.TestTrue(TEXT("2.6 goes to 3"), Problems[1].X == 5 && Problems[1].Level == 3);
		Test.TestTrue(TEXT("Under zero goes to 0"), Problems[2].X == 6 && Problems[2].Kind == DFSimTerrain::EHeightProblem::BelowZero && Problems[2].Level == 0);
		Test.TestTrue(TEXT("And is told in words"), DFSimTerrain::Describe(Problems[0], Request.Settings).Contains(TEXT("4, 2")));
	}
	DFSim::FTerrain Terrain;
	Test.TestFalse(TEXT("The bake refuses it, as the check says"), DFSimBakeTerrain::BakeWorld(World, Request, Terrain, Error));

	Test.TestTrue(*FString::Printf(TEXT("Snaps (%s)"), *Error), SnapHeights(World, Request, Moved, Error));
	Test.TestEqual(TEXT("Three points moved"), Moved, 3);
	Test.TestTrue(TEXT("Nothing is left to fix"), CheckHeights(World, Request, Problems, Error) && Problems.IsEmpty());
	Test.TestTrue(*FString::Printf(TEXT("And the bake takes it (%s)"), *Error), DFSimBakeTerrain::BakeWorld(World, Request, Terrain, Error));
	Test.TestTrue(TEXT("At the levels the check gave"), Terrain.HeightAt(4, 2) == 2 && Terrain.HeightAt(5, 2) == 3 && Terrain.HeightAt(6, 2) == 0);
	Test.TestEqual(TEXT("The hill was not touched"), Terrain.HeightAt(3, 2), 5);
	Test.TestEqual(TEXT("Nor the flat ground"), Terrain.HeightAt(10, 10), 0);

	// A map that runs off the Landscape is not snapped, and says where
	Request.OriginX = 5000.0f;
	Test.TestFalse(TEXT("Off the Landscape"), SnapHeights(World, Request, Moved, Error));
	Test.TestTrue(*FString::Printf(TEXT("Saying so (%s)"), *Error), Error.Contains(TEXT("not on the Landscape")));

	// A lattice that is not on the vertices cannot be set, and nothing is touched: with cells of a quad and a half, a point between two vertices that are 2.4 and 0
	Set(4, 3, 2.4f);
	Request = BakeRequest();
	Request.CellSize = 150.0f;
	Request.Settings.Width = 8;
	Request.Settings.Depth = 8;
	Test.TestTrue(TEXT("There is something to fix"), CheckHeights(World, Request, Problems, Error) && !Problems.IsEmpty());
	const int32 Before = Problems.Num();
	Test.TestFalse(TEXT("It is refused"), SnapHeights(World, Request, Moved, Error));
	Test.TestTrue(*FString::Printf(TEXT("Saying why (%s)"), *Error), Error.Contains(TEXT("not on a vertex")));
	Test.TestTrue(TEXT("And nothing moved"), CheckHeights(World, Request, Problems, Error) && Problems.Num() == Before);
	return true;
}

	// The overlay of a sculpted and painted Landscape, through the sampler of the bake
	bool RunPreviewCases(FAutomationTestBase& Test, UWorld& World)
	{
		using namespace DFSimLandscapeTools;

		FString Error;
		ClearLandscapes(World);
		ALandscape* Landscape = CreateLandscape(World, FCreateRequest(), Error);
		if (!Test.TestNotNull(*FString::Printf(TEXT("A Landscape to preview (%s)"), *Error), Landscape))
		{
			return false;
		}
		ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
		{
			// With rendering, edits are made in the first edit layer, as an artist makes them, so that composing the layers keeps them; without it nothing composes and the
			// edit goes straight into the heightmap
			TOptional<FScopedSetLandscapeEditingLayer> Scope;
			if (!GUsingNullRHI)
			{
				Scope.Emplace(Landscape, Landscape->GetEditLayerConst(0)->GetGuid());
			}
			FLandscapeEditDataInterface EditData(Info);
			const uint16 Off = LandscapeDataAccess::GetTexHeight(2.4f);
			EditData.SetHeightData(4, 2, 4, 2, &Off, 0, true);
			ULandscapeLayerInfoObject* Layer = nullptr;
			for (const FLandscapeInfoLayerSettings& Settings : Info->Layers)
			{
				if (Settings.LayerName == FName("Blocked"))
				{
					Layer = Settings.LayerInfoObj;
				}
			}
			if (Test.TestNotNull(TEXT("With the Blocked layer"), Layer))
			{
				TArray<uint8> Weights;
				Weights.Init(255, 2 * 2);
				EditData.SetAlphaData(Layer, 10, 10, 11, 11, Weights.GetData(), 0);
			}
			EditData.Flush();
		}
		DFSimBakeTerrain::FRequest Request = BakeRequest();
		DFSimTerrain::FBakeSampler Sampler;
		Test.TestTrue(*FString::Printf(TEXT("A sampler (%s)"), *Error), DFSimBakeTerrain::MakeSampler(World, Request, Sampler, Error));
		DFSimTerrainPreview::FPreview Preview;
		DFSimTerrainPreview::Build(Request, Sampler, Preview);
		Test.TestEqual(TEXT("One point is wrong"), Preview.Problems, 1);
		Test.TestTrue(TEXT("Marked where it is, at its own height"), Preview.Markers.Num() == 1 && Preview.Markers[0].Location.Equals(FVector(400.0, 200.0, 240.0), 1.0));
		Test.TestTrue(TEXT("The painted cell is blocked"), Preview.Blocked >= 1);
		Test.TestEqual(TEXT("And there is no ore"), Preview.Ore, 0);
		Test.TestTrue(TEXT("The grid is there, and a line by the wrong point is orange"), Preview.Lines.Num() >= 2 * 32 * 33 && Preview.Lines.ContainsByPredicate([](const DFSimTerrainPreview::FLine& Line) { return Line.Color == DFSimTerrainPreview::ProblemColor; }));
		return true;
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
		// With rendering, edits are made in the first edit layer, as an artist makes them, so that composing the layers keeps them; without it nothing composes and the
		// edit goes straight into the heightmap
		TOptional<FScopedSetLandscapeEditingLayer> Scope;
		if (!GUsingNullRHI)
		{
			Scope.Emplace(Landscape, Landscape->GetEditLayerConst(0)->GetGuid());
		}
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
	return RunHeightCases(*this, *Fixture.World) && RunPreviewCases(*this, *Fixture.World);
}

#endif // WITH_DEV_AUTOMATION_TESTS
