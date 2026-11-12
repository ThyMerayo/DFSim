// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimFactoryInput.h"
#include "DFSimFactoryScene.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_VIEW_TERRAIN_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactoryViewTerrainTest, "DFSim.FactoryRuntime.View.Terrain", DFSIM_VIEW_TERRAIN_TEST_FLAGS)

bool FDFSimFactoryViewTerrainTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSimView;

	// Flat at level 0 but for a plateau at level 3 over the lattice points 4 to 9 on both axes: the cells 4 to 8 are flat on it, and the cells just before it are a ramp
	FTerrain Terrain(FFactorySimulation::Width, FFactorySimulation::Height);
	for (int32 Y = 4; Y <= 9; ++Y)
	{
		for (int32 X = 4; X <= 9; ++X)
		{
			Terrain.Heights[Y * (Terrain.Width + 1) + X] = 3;
		}
	}
	TestTrue(TEXT("It is terrain"), Terrain.IsValid());

	// The height of the ground between the points
	TestEqual(TEXT("Flat ground is level 0"), GroundHeightAt(Terrain, 50.0f, 50.0f, 100.0f), 0.0f);
	TestEqual(TEXT("The plateau is three tiles up"), GroundHeightAt(Terrain, 550.0f, 550.0f, 100.0f), 300.0f);
	TestEqual(TEXT("Halfway up the ramp is halfway"), GroundHeightAt(Terrain, 350.0f, 550.0f, 100.0f), 150.0f);
	TestEqual(TEXT("A tile size scales it"), GroundHeightAt(Terrain, 1100.0f, 1100.0f, 200.0f), 600.0f);
	TestEqual(TEXT("Off the map takes the edge"), GroundHeightAt(Terrain, -500.0f, -500.0f, 100.0f), 0.0f);
	TestEqual(TEXT("Also at the far edge"), GroundHeightAt(Terrain, 9000.0f, 9000.0f, 100.0f), 0.0f);

	FFactorySimulation Sim(1, FContent::MakeBase(), Terrain);
	TestEqual(TEXT("A box on the plateau stands at its level"), BoxBase(Terrain, Sim.BoxFor(5, 5, static_cast<int32>(EBuilding::Chest), 0), 100.0f), 300.0f);
	TestEqual(TEXT("A box on flat ground at 0"), BoxBase(Terrain, Sim.BoxFor(20, 20, static_cast<int32>(EBuilding::Chest), 0), 100.0f), 0.0f);

	FFactoryScene Scene;
	BuildFactoryScene(Sim, 100.0f, Scene);
	TestEqual(TEXT("Still a slab for every tile"), Scene.Get(ELayer::Ground).Num(), FFactorySimulation::TileCount);
	const auto Slab = [&Scene](int32 X, int32 Y) { return Scene.Get(ELayer::Ground)[Y * FFactorySimulation::Width + X]; };
	TestTrue(TEXT("Flat ground is where it was"), Slab(0, 0).GetLocation().Equals(FVector(50.0, 50.0, 2.0), 0.01));
	TestTrue(TEXT("The plateau's slab is on the plateau"), Slab(5, 5).GetLocation().Equals(FVector(550.0, 550.0, 302.0), 0.01));
	TestTrue(TEXT("Lying flat"), Slab(5, 5).GetRotation().RotateVector(FVector::ZAxisVector).Equals(FVector::ZAxisVector, 0.001));
	TestTrue(TEXT("A ramp's slab is at the middle of its corners"), Slab(3, 5).GetLocation().Equals(FVector(350.0, 550.0, 152.0), 0.01));
	TestTrue(TEXT("And rises toward +X"), Slab(3, 5).GetRotation().RotateVector(FVector::XAxisVector).Z > 0.5);
	TestTrue(TEXT("Not toward +Y"), FMath::Abs(Slab(3, 5).GetRotation().RotateVector(FVector::YAxisVector).Z) < 0.001);

	// Structures stand on it, with what they carry
	const int32 Chest = static_cast<int32>(EBuilding::Chest);
	TestEqual(TEXT("A chest on the plateau is placed at level 3"), PlacementLevel(Sim, 5, 5, Chest, 0), 3);
	TestEqual(TEXT("On the flat at 0"), PlacementLevel(Sim, 20, 20, Chest, 0), 0);
	TestEqual(TEXT("Over a ramp at its lowest point, which the simulation refuses"), PlacementLevel(Sim, 3, 5, Chest, 0), 0);
	TestEqual(TEXT("Off the map at 0"), PlacementLevel(Sim, -1, 5, Chest, 0), 0);
	TestEqual(TEXT("The level of a cell's ground"), GroundLevelAt(Terrain, 5, 5), 3);
	TestTrue(TEXT("A click on level 0 of the plateau is refused"), Sim.Apply(PlaceCommand(5, 5, EBuilding::Chest, EDirection::East)) == EFactoryResult::Unsupported || Sim.CheckPlace(5, 5, Chest, 0, 0) != EFactoryResult::Done);
	TestTrue(TEXT("The ramp is refused at its own level"), Sim.CheckPlace(3, 5, Chest, 0, PlacementLevel(Sim, 3, 5, Chest, 0)) != EFactoryResult::Done);
	TestTrue(TEXT("A chest on the plateau at the level the view asks for"), Sim.Apply(PlaceCommand(5, 5, EBuilding::Chest, EDirection::East, PlacementLevel(Sim, 5, 5, Chest, 0))) == EFactoryResult::Done);
	TestTrue(TEXT("A chest on the flat"), Sim.Apply(PlaceCommand(20, 20, EBuilding::Chest, EDirection::East, PlacementLevel(Sim, 20, 20, Chest, 0))) == EFactoryResult::Done);
	BuildFactoryScene(Sim, 100.0f, Scene);
	const TArray<FTransform>& Chests = Scene.GetKind(static_cast<uint32>(EBuilding::Chest));
	TestEqual(TEXT("Two chests"), Chests.Num(), 2);
	float Raised = -1.0f;
	float Low = -1.0f;
	for (const FTransform& Drawn : Chests)
	{
		(Drawn.GetLocation().X < 1000.0 ? Raised : Low) = static_cast<float>(Drawn.GetLocation().Z);
	}
	TestEqual(TEXT("The chest on the flat is where it always was (an empty store is a low block)"), Low, 15.0f);
	TestEqual(TEXT("The chest on the plateau is three tiles higher"), Raised, 315.0f);
	const FBox Marks = [&Scene] {
		FBox Box(ForceInit);
		for (const FTransform& Owner : Scene.Owners[0])
		{
			Box += Owner.GetLocation();
		}
		return Box;
	}();
	TestTrue(TEXT("Its mark of the owner goes up with it"), Marks.IsValid && Marks.Max.Z > 300.0 && Marks.Min.Z < 100.0);

	const FStructureDef& Def = Sim.GetContent().GetDef(static_cast<uint32>(EBuilding::Chest));
	const FKindLook Look = MakeKindLooks(Sim.GetContent())[static_cast<int32>(EBuilding::Chest)];
	TestTrue(TEXT("A ghost on the plateau is raised by its base"),
		GhostTransform(Look, Def, Sim.BoxFor(6, 6, static_cast<int32>(EBuilding::Chest), 0), EDirection::East, 100.0f, 300.0f).GetLocation().Z > 300.0);
	TestTrue(TEXT("And with no base it is on the floor"),
		GhostTransform(Look, Def, Sim.BoxFor(6, 6, static_cast<int32>(EBuilding::Chest), 0), EDirection::East, 100.0f).GetLocation().Z < 100.0);

	// Aiming: a ray meets the ground where it is drawn
	FVector Hit;
	TestTrue(TEXT("Straight down onto the plateau"), RayToTerrain(Terrain, FVector(550, 550, 2000), FVector(0, 0, -1), 100.0f, 5000.0f, Hit));
	TestTrue(TEXT("It lands on top of it"), Hit.Equals(FVector(550, 550, 300), 0.1));
	const FVector From(50, 550, 400);
	const FVector Slant = FVector(1, 0, -0.2).GetSafeNormal();
	int32 X = 0;
	int32 Y = 0;
	TestTrue(TEXT("A slanted ray is stopped by the hill"), AimTile(Terrain, From, Slant, 100.0f, 5000.0f, X, Y));
	TestTrue(TEXT("At tile 5, 5 on the plateau"), X == 5 && Y == 5);
	TestTrue(TEXT("The flat plane would have given a tile far behind it"), AimTile(From, Slant, 100.0f, 5000.0f, X, Y) && X > 15);
	TestFalse(TEXT("Out of reach it is not aimed at"), AimTile(Terrain, From, Slant, 100.0f, 300.0f, X, Y));
	TestFalse(TEXT("Up in the air is not aimed at"), AimTile(Terrain, From, FVector(1, 0, 1).GetSafeNormal(), 100.0f, 5000.0f, X, Y));
	TestFalse(TEXT("Past the map is not aimed at"), AimTile(Terrain, FVector(-500, 550, 50), FVector(-1, 0, -0.1).GetSafeNormal(), 100.0f, 5000.0f, X, Y));
	// What the click asks for reaches the simulation with the level, and a removal finds what it placed
	TestTrue(TEXT("Remove takes the level"), Sim.Apply(RemoveCommand(5, 5, 0)) != EFactoryResult::Done);
	TestTrue(TEXT("Remove at the ground level takes it down"), Sim.Apply(RemoveCommand(5, 5, GroundLevelAt(Terrain, 5, 5))) == EFactoryResult::Done);
	TestTrue(TEXT("Flat ground is picked as the plane did"), AimTile(Terrain, FVector(250, 250, 170), FVector(1, 0, -1).GetSafeNormal(), 100.0f, 1000.0f, X, Y) && X == 4 && Y == 2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
