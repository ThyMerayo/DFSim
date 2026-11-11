// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#include "DFSimTerrainAsset.h"
#include "Factory/FactorySimulation.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_TERRAIN_BAKE_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimTerrainBakeTest, "DFSim.FactoryRuntime.Terrain.Bake", DFSIM_TERRAIN_BAKE_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimTerrainAssetTest, "DFSim.FactoryRuntime.Terrain.Asset", DFSIM_TERRAIN_BAKE_TEST_FLAGS)

namespace
{
	using namespace DFSimTerrain;

	FBakeSettings SettingsOf(int32 Width, int32 Depth)
	{
		FBakeSettings Settings;
		Settings.Width = Width;
		Settings.Depth = Depth;
		return Settings;
	}

	// A source that is a stair going up a level every column, with a lake (blocked) in the cells 1 to 2 of row 0 and ore where the column and the row add up to 3
	FBakeSampler StairSource()
	{
		FBakeSampler Sampler;
		Sampler.Height = [](int32 X, int32 Y) { return TOptional<float>(static_cast<float>(X)); };
		Sampler.Blocked = [](int32 X, int32 Y) { return Y == 0 && X >= 1 && X <= 2 ? 1.0f : 0.0f; };
		Sampler.Ore = [](int32 X, int32 Y) { return X + Y == 3 ? 0.7f : 0.2f; };
		return Sampler;
	}
} // namespace

bool FDFSimTerrainBakeTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	FTerrain Terrain;
	FString Error;
	TestTrue(*FString::Printf(TEXT("A stair bakes (%s)"), *Error), Bake(SettingsOf(4, 3), StairSource(), Terrain, Error));
	TestTrue(TEXT("It is valid and the size of the map"), Terrain.IsValid() && Terrain.Width == 4 && Terrain.Depth == 3);
	TestTrue(TEXT("Every point is at the height of its column"), [&Terrain] {
		for (int32 Y = 0; Y <= 3; ++Y)
		{
			for (int32 X = 0; X <= 4; ++X)
			{
				if (Terrain.HeightAt(X, Y) != X)
				{
					return false;
				}
			}
		}
		return true;
	}());
	TestEqual(TEXT("A cell is on a slope, not flat"), Terrain.FlatHeight(0, 0, 1, 1), -1);
	TestTrue(TEXT("The lake is blocked and only the lake"), Terrain.KindAt(1, 0) == static_cast<uint8>(EGroundKind::Blocked) && Terrain.KindAt(2, 0) == static_cast<uint8>(EGroundKind::Blocked)
		&& Terrain.KindAt(0, 0) == static_cast<uint8>(EGroundKind::Buildable) && Terrain.KindAt(1, 1) == static_cast<uint8>(EGroundKind::Buildable));
	TestTrue(TEXT("Ore is where the weight is at the threshold or over"), Terrain.ResourceAt(3, 0) == 1 && Terrain.ResourceAt(2, 1) == 1 && Terrain.ResourceAt(0, 0) == 0);
	FBakeSettings Strict = SettingsOf(4, 3);
	Strict.Threshold = 0.8f;
	TestTrue(TEXT("Baked again with a higher threshold"), Bake(Strict, StairSource(), Terrain, Error));
	TestEqual(TEXT("There is no ore"), static_cast<int32>(Terrain.ResourceAt(3, 0)), 0);

	// A layer left out is none
	FBakeSampler Bare;
	Bare.Height = [](int32, int32) { return TOptional<float>(3.0f); };
	TestTrue(TEXT("A source with only heights bakes"), Bake(SettingsOf(2, 2), Bare, Terrain, Error));
	TestEqual(TEXT("Flat at the height"), Terrain.FlatHeight(0, 0, 2, 2), 3);
	TestTrue(TEXT("Everything buildable with no ore"), Terrain.Kinds[0] == 0 && Terrain.Resources[0] == 0);

	// Whole meters within the tolerance are taken as they are, others are not
	FBakeSampler Close;
	Close.Height = [](int32 X, int32) { return TOptional<float>(2.03f + (X == 1 ? 0.0f : -0.02f)); };
	TestTrue(TEXT("A height 3 cm off a whole level is that level"), Bake(SettingsOf(2, 1), Close, Terrain, Error) && Terrain.FlatHeight(0, 0, 2, 1) == 2);
	FBakeSampler Half;
	Half.Height = [](int32 X, int32 Y) { return TOptional<float>(X == 1 && Y == 1 ? 2.5f : 2.0f); };
	TestFalse(TEXT("Half a meter off is refused, not rounded"), Bake(SettingsOf(2, 2), Half, Terrain, Error));
	TestTrue(TEXT("Saying which point"), Error.Contains(TEXT("1, 1")) && Error.Contains(TEXT("whole")));
	TestEqual(TEXT("And nothing is left"), Terrain.Width, 0);

	// The zero level is taken off, and what is outside the levels is refused
	FBakeSampler High;
	High.Height = [](int32, int32) { return TOptional<float>(10.0f); };
	FBakeSettings Offset = SettingsOf(1, 1);
	Offset.ZeroLevel = 8.0f;
	TestTrue(TEXT("A zero level of 8"), Bake(Offset, High, Terrain, Error) && Terrain.FlatHeight(0, 0, 1, 1) == 2);
	Offset.ZeroLevel = 11.0f;
	TestFalse(TEXT("Under the zero level is refused"), Bake(Offset, High, Terrain, Error));
	FBakeSampler Tower;
	Tower.Height = [](int32, int32) { return TOptional<float>(static_cast<float>(MaxLevels)); };
	TestFalse(TEXT("At the build height is refused"), Bake(SettingsOf(1, 1), Tower, Terrain, Error));
	FBakeSampler Hole;
	Hole.Height = [](int32 X, int32 Y) { return X == 2 && Y == 0 ? TOptional<float>() : TOptional<float>(0.0f); };
	TestFalse(TEXT("A point the source has no height at is refused"), Bake(SettingsOf(2, 1), Hole, Terrain, Error));
	TestTrue(TEXT("Saying which"), Error.Contains(TEXT("2, 0")));
	TestFalse(TEXT("No size"), Bake(SettingsOf(0, 4), High, Terrain, Error));
	TestFalse(TEXT("A size that is too big"), Bake(SettingsOf(FTerrain::MaxSide + 1, 4), High, Terrain, Error));
	TestFalse(TEXT("No heights to take"), Bake(SettingsOf(1, 1), FBakeSampler(), Terrain, Error));

	// What is baked is a world: a 32 by 32 terrain with a plateau runs a simulation and the structure stands at the level of the ground
	FBakeSampler Plateau;
	Plateau.Height = [](int32 X, int32 Y) { return TOptional<float>(X >= 4 && X <= 8 && Y >= 4 && Y <= 8 ? 3.0f : 0.0f); };
	Plateau.Blocked = [](int32 X, int32 Y) { return X == 0 && Y == 0 ? 1.0f : 0.0f; };
	Plateau.Ore = [](int32 X, int32 Y) { return X == 10 && Y == 10 ? 1.0f : 0.0f; };
	TestTrue(*FString::Printf(TEXT("The plateau bakes (%s)"), *Error), Bake(SettingsOf(FFactorySimulation::Width, FFactorySimulation::Height), Plateau, Terrain, Error));
	FFactorySimulation Sim(1, FContent::MakeBase(), Terrain);
	FCommand Place;
	Place.Type = static_cast<uint16>(EFactoryCommand::Place);
	Place.Args[0] = 5;
	Place.Args[1] = 5;
	Place.Args[2] = static_cast<int32>(EBuilding::Chest);
	Place.Args[3] = 256 * 3;
	TestTrue(TEXT("A chest on the plateau at its level"), Sim.Apply(Place) == EFactoryResult::Done);
	Place.Args[3] = 0;
	Place.Args[0] = 0;
	Place.Args[1] = 0;
	TestTrue(TEXT("Not on the blocked cell"), Sim.Apply(Place) == EFactoryResult::Unbuildable);
	Place.Args[0] = 10;
	Place.Args[1] = 10;
	Place.Args[2] = static_cast<int32>(EBuilding::Miner);
	TestTrue(TEXT("A miner on the baked ore"), Sim.Apply(Place) == EFactoryResult::Done);
	return true;
}

bool FDFSimTerrainAssetTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	FTerrain Terrain;
	FString Error;
	TestTrue(TEXT("Terrain to keep"), Bake(SettingsOf(4, 3), StairSource(), Terrain, Error));
	TStrongObjectPtr<UDFSimTerrainAsset> Asset(NewObject<UDFSimTerrainAsset>(GetTransientPackage()));
	Asset->SetTerrain(Terrain);
	TestTrue(TEXT("The asset has the size"), Asset->Width == 4 && Asset->Depth == 3);
	TestEqual(TEXT("And the hash, in hex"), Asset->Hash, FString::Printf(TEXT("%016llx"), Terrain.Hash()));

	FTerrain Back;
	TestTrue(*FString::Printf(TEXT("It gives the terrain back (%s)"), *Error), Asset->GetTerrain(Back, Error));
	TestEqual(TEXT("The same"), Back.Hash(), Terrain.Hash());

	// Bytes that are not terrain are an error with a reason, and give nothing
	Asset->Bytes.SetNum(Asset->Bytes.Num() - 1);
	FTerrain Broken;
	TestFalse(TEXT("A cut asset is refused"), Asset->GetTerrain(Broken, Error));
	TestFalse(TEXT("With a reason"), Error.IsEmpty());
	TestEqual(TEXT("And nothing"), Broken.Width, 0);
	Asset->Bytes.Reset();
	TestFalse(TEXT("An empty one is refused"), Asset->GetTerrain(Broken, Error));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
