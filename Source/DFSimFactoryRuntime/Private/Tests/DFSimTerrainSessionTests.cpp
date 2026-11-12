// Copyright Diego Merayo Merayo. All Rights Reserved

#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

#include "DFSimContentSession.h"
#include "DFSimSessionParams.h"
#include "DFSimTerrainAsset.h"
#include "Factory/FactorySimulation.h"
#include "Replay/Replay.h"
#include "Snapshot/Snapshot.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimTerrainSessionTest, "DFSim.FactoryRuntime.Terrain.Session", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
	// A terrain asset that exists in the registry for the length of a test, in memory
	struct FTerrainSessionAsset
	{
		UDFSimTerrainAsset* Asset = nullptr;
		UPackage* Package = nullptr;

		FTerrainSessionAsset(const TCHAR* Name, const DFSim::FTerrain& Terrain)
		{
			Package = CreatePackage(*FString::Printf(TEXT("/Temp/DFSimTerrainSession/%s"), Name));
			Asset = NewObject<UDFSimTerrainAsset>(Package, Name, RF_Public | RF_Standalone);
			Asset->SetTerrain(Terrain);
			FAssetRegistryModule::AssetCreated(Asset);
		}

		~FTerrainSessionAsset()
		{
			FAssetRegistryModule::AssetDeleted(Asset);
			Asset->ClearFlags(RF_Public | RF_Standalone);
			Asset->MarkAsGarbage();
			Package->MarkAsGarbage();
		}
	};

	// A terrain with a plateau, as big as the game
	DFSim::FTerrain Plateau()
	{
		DFSim::FTerrain Terrain(DFSim::FFactorySimulation::Width, DFSim::FFactorySimulation::Height);
		for (int32 Y = 4; Y <= 8; ++Y)
		{
			for (int32 X = 4; X <= 8; ++X)
			{
				Terrain.Heights[Y * (Terrain.Width + 1) + X] = 3;
			}
		}
		return Terrain;
	}
} // namespace

bool FDFSimTerrainSessionTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	const FTerrain Terrain = Plateau();
	TestTrue(TEXT("The terrain is valid"), Terrain.IsValid());
	const uint64 Hash = Terrain.Hash();
	FTerrainSessionAsset Kept(TEXT("DA_Plateau"), Terrain);
	FTerrainSessionAsset Small(TEXT("DA_Small"), FTerrain(4, 3));
	FString Error;

	// A terrain is found by its hash from the registry, and listed
	FTerrain Found;
	TestTrue(*FString::Printf(TEXT("The terrain is found by its hash (%s)"), *Error), DFSimContent::FindTerrain(Hash, Found, Error));
	TestEqual(TEXT("It is the same"), Found.Hash(), Hash);
	TestFalse(TEXT("A hash nobody has is not"), DFSimContent::FindTerrain(0x1234567812345678ull, Found, Error));
	TestTrue(TEXT("Saying so"), Error.Contains(TEXT("1234567812345678")));
	TestEqual(TEXT("And leaves nothing"), Found.Width, 0);
	TestFalse(TEXT("A terrain of another size is refused"), DFSimContent::FindTerrain(FTerrain(4, 3).Hash(), Found, Error));
	TestTrue(TEXT("Saying the sizes"), Error.Contains(TEXT("4 x 3")));
	TArray<DFSimContent::FTerrainInfo> Listed;
	DFSimContent::ListTerrains(Listed);
	TestTrue(TEXT("It is listed by name"), Listed.ContainsByPredicate([Hash](const DFSimContent::FTerrainInfo& Info) { return Info.Hash == Hash && Info.Name == TEXT("DA_Plateau"); }));

	// The host puts the terrain in the parameters, and refuses one that is not there
	FDFSimSessionParams Params;
	Params.Seed = 7;
	TestTrue(*FString::Printf(TEXT("The host sets the session up (%s)"), *Error), DFSimContent::SetUpSession(Params, {}, Error, Hash));
	TestEqual(TEXT("The parameters have the hash"), static_cast<uint64>(Params.TerrainHash), Hash);
	FDFSimSessionParams Nobody;
	TestFalse(TEXT("A terrain that is not there is refused"), DFSimContent::SetUpSession(Nobody, {}, Error, 0x1234567812345678ull));
	FDFSimSessionParams Plain;
	TestTrue(TEXT("No terrain is the seed's"), DFSimContent::SetUpSession(Plain, {}, Error) && Plain.TerrainHash == 0);

	// Every peer makes the simulation on that terrain, or none when it lacks it
	TUniquePtr<ISimulation> Sim = DFSimContent::MakeSessionSimulation(Params);
	TestTrue(TEXT("A simulation is made"), Sim.IsValid());
	if (!Sim.IsValid())
	{
		return false;
	}
	TestEqual(TEXT("It is in the world of the terrain"), Sim->GetWorldId(), Hash);
	TestEqual(TEXT("On the terrain"), static_cast<const FFactorySimulation&>(*Sim).GetTerrain().Hash(), Hash);
	FDFSimSessionParams Lacking = Params;
	Lacking.TerrainHash = static_cast<int64>(0x1234567812345678ull);
	AddExpectedError(TEXT("Cannot play this game"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("A peer without the terrain makes none"), DFSimContent::MakeSessionSimulation(Lacking).IsValid());
	TUniquePtr<ISimulation> Generated = DFSimContent::MakeSessionSimulation(Plain);
	TestTrue(TEXT("A game with no terrain is in the world of the seed"), Generated.IsValid() && Generated->GetWorldId() == 0);

	// A saved game and a recorded one say their world, and are loaded into it only
	for (int32 Tick = 0; Tick < 5; ++Tick)
	{
		Sim->Step(nullptr, 0);
	}
	const FSnapshot Snapshot = FSnapshot::Capture(*Sim, FFactorySimulation::Version);
	TestEqual(TEXT("The snapshot has the world"), Snapshot.WorldId, Hash);
	FByteWriter Writer;
	Snapshot.Write(Writer);
	FSnapshot Back;
	FByteReader Reader(Writer.Bytes.GetData(), Writer.Bytes.Num());
	TestTrue(TEXT("It reads back"), FSnapshot::Read(Reader, Back) && Back.WorldId == Hash);
	TUniquePtr<ISimulation> Restored = DFSimContent::MakeSnapshotSimulation(Back, 7, FFactorySimulation::Version);
	TestTrue(TEXT("It is loaded into the terrain's world"), Restored.IsValid() && Restored->Hash() == Sim->Hash() && Restored->GetWorldId() == Hash);
	FFactorySimulation Elsewhere(7, FContent::MakeBase());
	TestFalse(TEXT("And not into another world"), Snapshot.Restore(Elsewhere, FFactorySimulation::Version));

	FReplay Replay;
	Replay.WorldId = Hash;
	Replay.Seed = 7;
	Replay.SimVersion = FFactorySimulation::Version;
	FByteWriter ReplayWriter;
	Replay.Write(ReplayWriter);
	FReplay ReplayBack;
	FByteReader ReplayReader(ReplayWriter.Bytes.GetData(), ReplayWriter.Bytes.Num());
	TestTrue(TEXT("A replay keeps its world"), FReplay::Read(ReplayReader, ReplayBack) && ReplayBack.WorldId == Hash);
	TUniquePtr<ISimulation> Replayed = DFSimContent::MakeReplaySimulation(ReplayBack);
	TestTrue(TEXT("And is replayed in it"), Replayed.IsValid() && Replayed->GetWorldId() == Hash);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
