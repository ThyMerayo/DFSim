// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimFactoryInput.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_INPUT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactoryInputTest, "DFSim.FactoryRuntime.View.Input", DFSIM_INPUT_TEST_FLAGS)

bool FDFSimFactoryInputTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSimView;

	// Rays to the ground: straight down as an orthographic camera's, slanted as a perspective one's
	FVector Hit;
	TestTrue(TEXT("Straight down"), RayToGround(FVector(250, 340, 3000), FVector(0, 0, -1), Hit));
	TestTrue(TEXT("Lands below the origin"), Hit.Equals(FVector(250, 340, 0), 0.01));
	TestTrue(TEXT("Slanted"), RayToGround(FVector(0, 0, 1000), FVector(1, 0, -1).GetSafeNormal(), Hit));
	TestTrue(TEXT("Lands a thousand along"), Hit.Equals(FVector(1000, 0, 0), 0.01));
	TestFalse(TEXT("Parallel to the ground never lands"), RayToGround(FVector(0, 0, 1000), FVector(1, 0, 0), Hit));
	TestFalse(TEXT("Pointing away never lands"), RayToGround(FVector(0, 0, 1000), FVector(0, 0, 1), Hit));

	// Tiles under points: the grid's corners and a step outside each side
	int32 X = -1;
	int32 Y = -1;
	TestTrue(TEXT("First tile"), TileAt(FVector(1, 1, 0), 100.0f, X, Y));
	TestTrue(TEXT("Which is 0, 0"), X == 0 && Y == 0);
	TestTrue(TEXT("Middle of a tile"), TileAt(FVector(1250, 340, 0), 100.0f, X, Y));
	TestTrue(TEXT("Is 12, 3"), X == 12 && Y == 3);
	TestTrue(TEXT("Last tile"), TileAt(FVector(3199, 3199, 0), 100.0f, X, Y));
	TestTrue(TEXT("Is the last"), X == FFactorySimulation::Width - 1 && Y == FFactorySimulation::Height - 1);
	TestFalse(TEXT("Left of the grid"), TileAt(FVector(-1, 50, 0), 100.0f, X, Y));
	TestFalse(TEXT("Above the grid"), TileAt(FVector(50, -1, 0), 100.0f, X, Y));
	TestFalse(TEXT("Right of the grid"), TileAt(FVector(3200, 50, 0), 100.0f, X, Y));
	TestFalse(TEXT("Below the grid"), TileAt(FVector(50, 3200, 0), 100.0f, X, Y));
	TestTrue(TEXT("Tile size scales it"), TileAt(FVector(250, 250, 0), 50.0f, X, Y));
	TestTrue(TEXT("To 5, 5"), X == 5 && Y == 5);

	// Four quarter turns bring a building back, going round as the arrows on screen do
	EDirection Way = EDirection::East;
	const EDirection Around[4] = { EDirection::South, EDirection::West, EDirection::North, EDirection::East };
	for (const EDirection Expected : Around)
	{
		Way = Rotated(Way);
		TestTrue(TEXT("Next way round"), Way == Expected);
	}

	// What a click asks the simulation for, run through one
	FFactorySimulation Sim(3);
	int32 OreX = -1;
	int32 OreY = -1;
	for (int32 Index = 0; Index < FFactorySimulation::TileCount && OreX < 0; ++Index)
	{
		if (Sim.GetTile(Index % FFactorySimulation::Width, Index / FFactorySimulation::Width).Ore != 0)
		{
			OreX = Index % FFactorySimulation::Width;
			OreY = Index / FFactorySimulation::Width;
		}
	}
	FCommand Place = PlaceCommand(OreX, OreY, EBuilding::Miner, EDirection::South);
	Place.Player = 2;
	TestTrue(TEXT("Placing a miner on ore works"), Sim.Apply(Place) == EFactoryResult::Done);
	const FTile& Built = Sim.GetTile(OreX, OreY);
	TestTrue(TEXT("It is a miner"), Built.Building == static_cast<KindIndex>(EBuilding::Miner));
	TestTrue(TEXT("Facing the way asked"), Built.Direction == static_cast<uint8>(EDirection::South));
	TestEqual(TEXT("Owned by the player who clicked"), int32(Built.Owner), 2);
	TestTrue(TEXT("Placing again is refused"), Sim.Apply(Place) == EFactoryResult::Occupied);
	TestTrue(TEXT("Removing takes it down"), Sim.Apply(RemoveCommand(OreX, OreY)) == EFactoryResult::Done);
	TestTrue(TEXT("The tile is empty"), Sim.GetTile(OreX, OreY).Building == static_cast<KindIndex>(EBuilding::None));
	TestTrue(TEXT("Removing nothing is refused"), Sim.Apply(RemoveCommand(OreX, OreY)) == EFactoryResult::Empty);

	// The cursor: the tile's corners going round it, and a line from its middle toward the facing side
	FVector Corners[4];
	TileCorners(4, 7, 100.0f, Corners, 100.0f);
	TestTrue(TEXT("Top left"), Corners[0].Equals(FVector(400, 700, 100), 0.01));
	TestTrue(TEXT("Top right"), Corners[1].Equals(FVector(500, 700, 100), 0.01));
	TestTrue(TEXT("Bottom right"), Corners[2].Equals(FVector(500, 800, 100), 0.01));
	TestTrue(TEXT("Bottom left"), Corners[3].Equals(FVector(400, 800, 100), 0.01));
	FVector From;
	FVector To;
	FacingLine(4, 7, EDirection::East, 100.0f, From, To, 100.0f);
	TestTrue(TEXT("Starts in the middle"), From.Equals(FVector(450, 750, 100), 0.01));
	TestTrue(TEXT("East goes to larger X"), To.Equals(FVector(490, 750, 100), 0.01));
	FacingLine(4, 7, EDirection::North, 100.0f, From, To);
	TestTrue(TEXT("North is up the screen, to smaller Y"), To.Equals(FVector(450, 710, 0), 0.01));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
