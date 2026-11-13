// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Engine/World.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "Misc/AutomationTest.h"
#include "RHI.h"
#include "UObject/Package.h"

#include "DFSimBakeTerrainCommandlet.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimBakeLandscapeTest, "DFSim.FactoryEditor.BakeLandscape", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
	constexpr int32 LandscapeQuads = 63;
	constexpr int32 LandscapeSide = LandscapeQuads + 1;

	// A Landscape of one component, a meter a quad, with a hill of steps (the height of a quad is its column over 8 plus four times its row over 16, in whole meters), a
	// patch of the Blocked layer and a patch of the Ore layer, in a world made in memory
	struct FHilly
	{
		UWorld* World = nullptr;
		ALandscape* Landscape = nullptr;

		FHilly()
		{
			World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("DFSimBakeLandscapeTest"), GetTransientPackage());
			Landscape = World->SpawnActor<ALandscape>(FVector::ZeroVector, FRotator::ZeroRotator);
			Landscape->SetActorRelativeScale3D(FVector(100.0, 100.0, 100.0));

			TArray<uint16> Heights;
			Heights.SetNumUninitialized(LandscapeSide * LandscapeSide);
			for (int32 Y = 0; Y < LandscapeSide; ++Y)
			{
				for (int32 X = 0; X < LandscapeSide; ++X)
				{
					Heights[Y * LandscapeSide + X] = static_cast<uint16>(32768 + (HeightOf(X, Y)) * 128);
				}
			}
			TMap<FGuid, TArray<uint16>> HeightData;
			HeightData.Add(FGuid(), MoveTemp(Heights));
			TMap<FGuid, TArray<FLandscapeImportLayerInfo>> LayerData;
			LayerData.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());
			Landscape->Import(FGuid::NewGuid(), 0, 0, LandscapeSide - 1, LandscapeSide - 1, 1, LandscapeQuads, HeightData, TEXT(""), LayerData, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
			ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
			if (Info != nullptr)
			{
				Info->UpdateLayerInfoMap(Landscape);
			}
			// The layers are painted the way an artist's strokes are, into the edit data
			for (const FName Name : { FName("Blocked"), FName("Ore") })
			{
				ULandscapeLayerInfoObject* LayerInfo = NewObject<ULandscapeLayerInfoObject>(GetTransientPackage());
				LayerInfo->SetLayerName(Name, false);
				Landscape->AddTargetLayer(Name, FLandscapeTargetLayerSettings(LayerInfo));
				if (Info != nullptr)
				{
					Info->UpdateLayerInfoMap(Landscape);
				}
				TArray<uint8> Weights;
				Weights.SetNumZeroed(LandscapeSide * LandscapeSide);
				for (int32 Y = 0; Y < LandscapeSide; ++Y)
				{
					for (int32 X = 0; X < LandscapeSide; ++X)
					{
						const bool bBlocked = X >= 10 && X <= 14 && Y >= 3 && Y <= 5;
						const bool bOre = X >= 20 && X <= 23 && Y >= 25 && Y <= 28;
						Weights[Y * LandscapeSide + X] = (Name == "Blocked" ? bBlocked : bOre) ? 255 : 0;
					}
				}
				// With rendering, edits are made in the first edit layer, as an artist makes them, so that composing the layers keeps them; without it nothing composes and the
				// edit goes straight into the heightmap
				TOptional<FScopedSetLandscapeEditingLayer> Scope;
				if (!GUsingNullRHI)
				{
					Scope.Emplace(Landscape, Landscape->GetEditLayerConst(0)->GetGuid());
				}
				FLandscapeEditDataInterface EditData(Info);
				EditData.SetAlphaData(LayerInfo, 0, 0, LandscapeSide - 1, LandscapeSide - 1, Weights.GetData(), LandscapeSide);
				EditData.Flush();
			}
		}

		~FHilly()
		{
			if (World != nullptr)
			{
				World->DestroyWorld(false);
			}
		}

		static int32 HeightOf(int32 X, int32 Y) { return X / 8 + 4 * (Y / 16); }
	};
} // namespace

bool FDFSimBakeLandscapeTest::RunTest(const FString& Parameters)
{
	using namespace DFSimBakeTerrain;

	FHilly Hilly;
	if (!TestNotNull(TEXT("A world with a Landscape"), Hilly.Landscape) || !TestNotNull(TEXT("With info"), Hilly.Landscape->GetLandscapeInfo()))
	{
		return false;
	}

	FRequest Request;
	Request.Settings.Width = 32;
	Request.Settings.Depth = 32;
	Request.BlockedLayer = TEXT("Blocked");
	Request.OreLayer = TEXT("Ore");
	DFSim::FTerrain Terrain;
	FString Error;
	if (!TestTrue(*FString::Printf(TEXT("A hilly Landscape bakes (%s)"), *Error), BakeWorld(*Hilly.World, Request, Terrain, Error)))
	{
		return false;
	}
	TestTrue(TEXT("It is valid and 32 by 32"), Terrain.IsValid() && Terrain.Width == 32 && Terrain.Depth == 32);

	// Heights: the column goes along X and the row along Y, as the simulation reads them
	bool bHeights = true;
	for (int32 Y = 0; Y <= 32; ++Y)
	{
		for (int32 X = 0; X <= 32; ++X)
		{
			bHeights = bHeights && Terrain.HeightAt(X, Y) == FHilly::HeightOf(X, Y);
		}
	}
	TestTrue(TEXT("Every lattice point is at the height of its quad"), bHeights);
	TestEqual(TEXT("Rising along the columns"), Terrain.HeightAt(31, 0), 3);
	TestEqual(TEXT("And along the rows"), Terrain.HeightAt(0, 31), 4);

	// Paint layers
	TestTrue(TEXT("The painted patch is blocked"), Terrain.KindAt(11, 3) == static_cast<uint8>(DFSim::EGroundKind::Blocked) && Terrain.KindAt(12, 4) == static_cast<uint8>(DFSim::EGroundKind::Blocked));
	TestTrue(TEXT("And only it"), Terrain.KindAt(0, 0) == 0 && Terrain.KindAt(20, 20) == 0 && Terrain.KindAt(11, 10) == 0 && Terrain.KindAt(3, 11) == 0);
	TestTrue(TEXT("Ore is on its patch"), Terrain.ResourceAt(21, 26) == 1 && Terrain.ResourceAt(22, 27) == 1);
	TestTrue(TEXT("And not elsewhere"), Terrain.ResourceAt(0, 0) == 0 && Terrain.ResourceAt(11, 3) == 0 && Terrain.ResourceAt(26, 21) == 0);

	// An origin moves the map over the Landscape
	Request.OriginX = 400.0f;
	DFSim::FTerrain Moved;
	TestTrue(*FString::Printf(TEXT("A map 4 quads along (%s)"), *Error), BakeWorld(*Hilly.World, Request, Moved, Error));
	TestEqual(TEXT("Its first column is the fifth"), Moved.HeightAt(0, 0), FHilly::HeightOf(4, 0));
	TestEqual(TEXT("And its last the 37th"), Moved.HeightAt(32, 20), FHilly::HeightOf(36, 20));

	// Things that are refused say why
	Request.OriginX = 0.0f;
	Request.OreLayer = TEXT("Lava");
	TestFalse(TEXT("A layer the Landscape does not have"), BakeWorld(*Hilly.World, Request, Moved, Error));
	TestTrue(TEXT("Named in the reason"), Error.Contains(TEXT("Lava")));
	Request.OreLayer.Reset();
	Request.OriginX = 5000.0f;
	TestFalse(TEXT("A map that runs off the Landscape"), BakeWorld(*Hilly.World, Request, Moved, Error));
	TestTrue(*FString::Printf(TEXT("Names a point with no height (%s)"), *Error), Error.Contains(TEXT("no height")));
	UWorld* Empty = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("DFSimBakeEmptyTest"), GetTransientPackage());
	TestFalse(TEXT("A world with no Landscape"), BakeWorld(*Empty, FRequest(), Moved, Error));
	TestTrue(TEXT("Says so"), Error.Contains(TEXT("no Landscape")));
	Empty->DestroyWorld(false);

	// Into an asset: made with the terrain, and written over by a new bake, with nothing made when the bake is refused
	Request.OriginX = 0.0f;
	Request.OriginY = 0.0f;
	Request.OreLayer = TEXT("Ore");
	Request.OriginX = 400.0f;
	DFSim::FTerrain Shifted;
	TestTrue(TEXT("The shifted map bakes"), BakeWorld(*Hilly.World, Request, Shifted, Error));
	Request.OriginX = 0.0f;
	UDFSimTerrainAsset* Asset = nullptr;
	if (TestTrue(*FString::Printf(TEXT("Baked into an asset (%s)"), *Error), BakeToAsset(*Hilly.World, Request, TEXT("/Game/DFSimBakeTest/DA_Terrain"), Asset, Error)) && TestNotNull(TEXT("There is an asset"), Asset))
	{
		DFSim::FTerrain Held;
		TestTrue(TEXT("It holds the terrain"), Asset->GetTerrain(Held, Error) && Held.Hash() == Terrain.Hash() && Asset->Width == 32 && Asset->Depth == 32);
		TestEqual(TEXT("With its hash shown"), Asset->Hash, FString::Printf(TEXT("%016llx"), Terrain.Hash()));
		Request.OriginX = 400.0f;
		UDFSimTerrainAsset* Again = nullptr;
		TestTrue(TEXT("Baked again"), BakeToAsset(*Hilly.World, Request, TEXT("/Game/DFSimBakeTest/DA_Terrain"), Again, Error));
		TestTrue(TEXT("Into the same asset"), Again == Asset);
		TestEqual(TEXT("With the new hash"), Asset->Hash, FString::Printf(TEXT("%016llx"), Shifted.Hash()));
		Request.OriginX = 5000.0f;
		UDFSimTerrainAsset* Refused = nullptr;
		TestFalse(TEXT("A refused bake"), BakeToAsset(*Hilly.World, Request, TEXT("/Game/DFSimBakeTest/DA_Terrain"), Refused, Error));
		TestTrue(TEXT("Makes none and leaves the asset as it was"), Refused == nullptr && Asset->Hash == FString::Printf(TEXT("%016llx"), Shifted.Hash()));
	}
	TestFalse(TEXT("A name that is not an asset's"), BakeToAsset(*Hilly.World, Request, TEXT("DA_Terrain"), Asset, Error));
	TestTrue(TEXT("Says so"), Error.Contains(TEXT("DA_Terrain")) && Asset == nullptr);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
