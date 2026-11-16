// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimFactoryBot.h"
#include "DFSimFactoryInput.h"
#include "DFSimFactoryScene.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_VIEW_SURFACE_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactoryViewSurfaceTest, "DFSim.FactoryRuntime.View.Surface", DFSIM_VIEW_SURFACE_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactoryBotTerrainTest, "DFSim.FactoryRuntime.View.BotTerrain", DFSIM_VIEW_SURFACE_TEST_FLAGS)

bool FDFSimFactoryViewSurfaceTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSimView;

	// The base game's content with a floor 3 by 3 and one level tall, which has a surface (the base game has none)
	FContent Content = FContent::MakeBase();
	FStructureDef Floor;
	Floor.Id = 7;
	Floor.Machine = Content.GetDef(static_cast<uint32>(EBuilding::Chest)).Machine;
	Floor.Width = 3;
	Floor.Depth = 3;
	Floor.bSurface = true;
	const int32 FloorKind = Content.AddKind(Floor);
	const int32 Chest = static_cast<int32>(EBuilding::Chest);

	FFactorySimulation Sim(1, Content, FTerrain(FFactorySimulation::Width, FFactorySimulation::Height));
	TestTrue(TEXT("A floor is built on the ground"), Sim.Apply(PlaceCommand(5, 5, static_cast<EBuilding>(FloorKind), EDirection::East, 0)) == EFactoryResult::Done);
	TestTrue(TEXT("A chest on the floor, a level up"), Sim.Apply(PlaceCommand(6, 6, EBuilding::Chest, EDirection::East, 1)) == EFactoryResult::Done);
	TestTrue(TEXT("And one on the ground far away"), Sim.Apply(PlaceCommand(20, 20, EBuilding::Chest, EDirection::East, 0)) == EFactoryResult::Done);

	// The scene draws each of them once, the chest on the floor a level (a tile) higher than the one on the ground
	FFactoryScene Scene;
	BuildFactoryScene(Sim, 100.0f, Scene);
	TestEqual(TEXT("The floor is drawn once"), Scene.GetKind(static_cast<uint32>(FloorKind)).Num(), 1);
	if (TestEqual(TEXT("And both chests"), Scene.GetKind(static_cast<uint32>(Chest)).Num(), 2))
	{
		double OnFloor = 0.0;
		double OnGround = 0.0;
		for (const FTransform& Transform : Scene.GetKind(static_cast<uint32>(Chest)))
		{
			(Transform.GetLocation().X < 1000.0 ? OnFloor : OnGround) = Transform.GetLocation().Z;
		}
		TestEqual(TEXT("The chest on the floor stands a tile higher"), OnFloor - OnGround, 100.0);
	}
	TestEqual(TEXT("Every cell still has its ground"), Scene.Get(ELayer::Ground).Num(), FFactorySimulation::TileCount);

	// The base of a box is its level when that is above the ground under it
	TestEqual(TEXT("A box a level up"), BoxBase(Sim.GetTerrain(), Sim.BoxFor(6, 6, Chest, 0, 1), 100.0f), 100.0f);

	// Aiming: a ray straight down at the floor meets its top, which is a surface a structure is built on
	FAim Aim;
	const FVector Down(0.0, 0.0, -1.0);
	TestTrue(TEXT("Aims at the floor"), AimAt(Sim, FVector(520.0, 520.0, 1000.0), Down, 100.0f, 1.0e9f, Aim));
	TestTrue(TEXT("Over a structure, on its surface"), Aim.bOnStructure && Aim.bOnSurface && Aim.SurfaceLevel == 1);
	TestTrue(TEXT("In its cell, named by its corner and level"), Aim.X == 5 && Aim.Y == 5 && Aim.TargetX == 5 && Aim.TargetY == 5 && Aim.TargetLevel == 0);

	// The chest on the floor has no surface: it is met, and taken down by its own level, but nothing is built on it
	TestTrue(TEXT("Aims at the chest"), AimAt(Sim, FVector(650.0, 650.0, 1000.0), Down, 100.0f, 1.0e9f, Aim));
	TestTrue(TEXT("It is the structure to take down, a level up"), Aim.bOnStructure && !Aim.bOnSurface && Aim.X == 6 && Aim.Y == 6 && Aim.TargetX == 6 && Aim.TargetY == 6 && Aim.TargetLevel == 1);

	// Bare ground is the ground's tile at its level
	TestTrue(TEXT("Aims at the ground"), AimAt(Sim, FVector(1550.0, 1550.0, 1000.0), Down, 100.0f, 1.0e9f, Aim));
	TestTrue(TEXT("Not a structure"), !Aim.bOnStructure && !Aim.bOnSurface && Aim.X == 15 && Aim.Y == 15 && Aim.TargetLevel == 0);

	// From the side, low, the floor is hit on its side: its cell, but not a surface
	TestTrue(TEXT("Aims along the ground"), AimAt(Sim, FVector(1200.0, 750.0, 50.0), FVector(-1.0, 0.0, 0.0), 100.0f, 1.0e9f, Aim));
	TestTrue(TEXT("It meets the floor's side"), Aim.bOnStructure && !Aim.bOnSurface && Aim.X == 7 && Aim.Y == 7 && Aim.TargetX == 5 && Aim.TargetLevel == 0);

	// Out of reach, and into the air
	TestFalse(TEXT("Out of reach"), AimAt(Sim, FVector(520.0, 520.0, 1000.0), Down, 100.0f, 500.0f, Aim));
	TestFalse(TEXT("Into the sky"), AimAt(Sim, FVector(520.0, 520.0, 1000.0), FVector(0.0, 0.0, 1.0), 100.0f, 1.0e9f, Aim));

	// A command made from what is aimed at is the simulation's to allow: a structure on the floor is built, and the chest is taken down by its level
	TestTrue(TEXT("Built on the floor where it was aimed"), AimAt(Sim, FVector(520.0, 520.0, 1000.0), Down, 100.0f, 1.0e9f, Aim)
		&& Sim.Apply(PlaceCommand(Aim.X, Aim.Y, EBuilding::Chest, EDirection::East, Aim.SurfaceLevel)) == EFactoryResult::Done);
	TestTrue(TEXT("Taken down by the level it stands at"), AimAt(Sim, FVector(650.0, 650.0, 1000.0), Down, 100.0f, 1.0e9f, Aim)
		&& Sim.Apply(RemoveCommand(Aim.TargetX, Aim.TargetY, Aim.TargetLevel)) == EFactoryResult::Done);
	return true;
}

bool FDFSimFactoryBotTerrainTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSimView;

	// Ore only on a plateau three levels up: a bot that builds at level 0 never gets a structure up there
	FTerrain Terrain(FFactorySimulation::Width, FFactorySimulation::Height);
	for (int32 Y = 4; Y <= 9; ++Y)
	{
		for (int32 X = 4; X <= 9; ++X)
		{
			Terrain.Heights[Y * (Terrain.Width + 1) + X] = 3;
		}
	}
	for (int32 Y = 5; Y <= 7; ++Y)
	{
		for (int32 X = 5; X <= 7; ++X)
		{
			Terrain.Resources[Y * Terrain.Width + X] = 1;
		}
	}
	TestTrue(TEXT("It is terrain"), Terrain.IsValid());
	FFactorySimulation Sim(1, FContent::MakeBase(), Terrain);
	FRandomStream Random(7);
	int32 Done = 0;
	for (int32 Step = 0; Step < 300; ++Step)
	{
		Done += Sim.Apply(BotCommand(Sim, Random)) == EFactoryResult::Done ? 1 : 0;
		Sim.Step(nullptr, 0);
	}
	TestTrue(*FString::Printf(TEXT("The bot built on the plateau (%d commands done)"), Done), Done > 5);
	int32 OnPlateau = 0;
	for (int32 Y = 0; Y < FFactorySimulation::Height; ++Y)
	{
		for (int32 X = 0; X < FFactorySimulation::Width; ++X)
		{
			const bool bPlateau = X >= 4 && X < 9 && Y >= 4 && Y < 9;
			TestTrue(TEXT("Nothing stands at level 0 on the plateau, or at level 3 off it"), !(bPlateau && Sim.GetTile(X, Y, 0).Building != 0) && !(!bPlateau && Sim.GetTile(X, Y, 3).Building != 0));
			OnPlateau += bPlateau && Sim.GetTile(X, Y, 3).Building != 0 ? 1 : 0;
		}
	}
	TestTrue(TEXT("Structures stand on the plateau"), OnPlateau > 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
