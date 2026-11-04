// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimFactoryScene.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_VIEW_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactorySceneTest, "DFSim.FactoryRuntime.View.Scene", DFSIM_VIEW_TEST_FLAGS)

bool FDFSimFactorySceneTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSimView;

	auto Place = [](int32 X, int32 Y, EBuilding Building, EDirection Direction) {
		FCommand Command;
		Command.Type = static_cast<uint16>(EFactoryCommand::Place);
		Command.Args[0] = X;
		Command.Args[1] = Y;
		Command.Args[2] = static_cast<int32>(Building);
		Command.Args[3] = static_cast<int32>(Direction);
		return Command;
	};

	FFactorySimulation Sim(1);
	FFactoryScene Empty;
	BuildFactoryScene(Sim, 100.0f, Empty);
	int32 OreTiles = 0;
	for (int32 Index = 0; Index < FFactorySimulation::TileCount; ++Index)
	{
		OreTiles += Sim.GetTile(Index % FFactorySimulation::Width, Index / FFactorySimulation::Width).Ore;
	}
	TestEqual(TEXT("A slab of ground for every tile"), Empty.Get(ELayer::Ground).Num(), FFactorySimulation::TileCount);
	TestEqual(TEXT("A slab of ore for every ore tile"), Empty.Get(ELayer::Ore).Num(), OreTiles);
	TestEqual(TEXT("No belts yet"), Empty.Get(ELayer::Belt).Num(), 0);
	TestEqual(TEXT("No items"), Empty.Get(ELayer::OreItem).Num() + Empty.Get(ELayer::PlateItem).Num(), 0);
	TestTrue(TEXT("The first slab is at the first tile's center"), Empty.Get(ELayer::Ground)[0].GetLocation().Equals(FVector(50.0, 50.0, 2.0), 0.01));

	// A belt facing north in column 5, row 5, with an ore on it, and a belt facing east with a plate
	const FCommand Commands[] = { Place(5, 5, EBuilding::Belt, EDirection::North), Place(6, 5, EBuilding::Belt, EDirection::East), Place(8, 8, EBuilding::Furnace, EDirection::South),
		Place(9, 8, EBuilding::Chest, EDirection::East) };
	Sim.Step(Commands, UE_ARRAY_COUNT(Commands));
	TestTrue(TEXT("Ore on a belt"), Sim.Inject(5, 5, static_cast<uint32>(EItem::Ore)));
	TestTrue(TEXT("A plate on a belt"), Sim.Inject(6, 5, static_cast<uint32>(EItem::Plate)));

	FFactoryScene Scene;
	BuildFactoryScene(Sim, 100.0f, Scene);
	TestEqual(TEXT("Two belts"), Scene.Get(ELayer::Belt).Num(), 2);
	TestEqual(TEXT("An arrow for each belt and the furnace"), Scene.Get(ELayer::Arrow).Num(), 3);
	TestEqual(TEXT("A furnace"), Scene.Get(ELayer::Furnace).Num(), 1);
	TestEqual(TEXT("A chest"), Scene.Get(ELayer::Chest).Num(), 1);
	TestEqual(TEXT("An ore item"), Scene.Get(ELayer::OreItem).Num(), 1);
	TestEqual(TEXT("A plate item"), Scene.Get(ELayer::PlateItem).Num(), 1);

	// Arrows sit a third of a tile ahead of the belt's middle: north is up the screen, east to the right
	const FVector NorthArrow = Scene.Get(ELayer::Arrow)[0].GetLocation();
	TestTrue(TEXT("North arrow"), FVector2D(NorthArrow.X, NorthArrow.Y).Equals(FVector2D(550.0, 520.0), 0.01));
	const FVector EastArrow = Scene.Get(ELayer::Arrow)[1].GetLocation();
	TestTrue(TEXT("East arrow"), FVector2D(EastArrow.X, EastArrow.Y).Equals(FVector2D(680.0, 550.0), 0.01));
	const FVector SouthArrow = Scene.Get(ELayer::Arrow)[2].GetLocation();
	TestTrue(TEXT("South arrow"), FVector2D(SouthArrow.X, SouthArrow.Y).Equals(FVector2D(850.0, 880.0), 0.01));
	TestTrue(TEXT("The ore item is on its belt"), FVector2D(Scene.Get(ELayer::OreItem)[0].GetLocation()).Equals(FVector2D(550.0, 550.0), 0.01));

	// Everything scales with the tile size, and the same state gives the same scene
	FFactoryScene Big;
	BuildFactoryScene(Sim, 200.0f, Big);
	TestTrue(TEXT("Twice the tiles, twice the distance"), Big.Get(ELayer::Furnace)[0].GetLocation().X > 1.99 * Scene.Get(ELayer::Furnace)[0].GetLocation().X);
	TestTrue(TEXT("And twice the size"), Big.Get(ELayer::Furnace)[0].GetScale3D().X > 1.99 * Scene.Get(ELayer::Furnace)[0].GetScale3D().X);
	FFactoryScene Again;
	BuildFactoryScene(Sim, 100.0f, Again);
	bool bSame = true;
	for (int32 Layer = 0; Layer < static_cast<int32>(ELayer::Count); ++Layer)
	{
		bSame &= Again.Layers[Layer].Num() == Scene.Layers[Layer].Num();
		for (int32 Index = 0; bSame && Index < Scene.Layers[Layer].Num(); ++Index)
		{
			bSame &= Again.Layers[Layer][Index].Equals(Scene.Layers[Layer][Index], 0.0f);
		}
	}
	TestTrue(TEXT("The same scene again"), bSame);

	// Taking a building down takes it off the scene
	const FCommand Remove[] = { [] {
		FCommand Command;
		Command.Type = static_cast<uint16>(EFactoryCommand::Remove);
		Command.Args[0] = 5;
		Command.Args[1] = 5;
		return Command;
	}() };
	Sim.Step(Remove, 1);
	FFactoryScene After;
	BuildFactoryScene(Sim, 100.0f, After);
	TestEqual(TEXT("One belt left"), After.Get(ELayer::Belt).Num(), 1);
	TestEqual(TEXT("And its ore went with the other"), After.Get(ELayer::OreItem).Num(), 0);

	// An assembler is a layer of its own with an arrow, and a gear on a belt is drawn as one
	{
		FFactorySimulation Gears(1);
		const FCommand Builds[] = { Place(5, 5, EBuilding::Belt, EDirection::East), Place(6, 5, EBuilding::Assembler, EDirection::East) };
		Gears.Step(Builds, UE_ARRAY_COUNT(Builds));
		TestTrue(TEXT("A gear on a belt"), Gears.Inject(5, 5, static_cast<uint32>(EItem::Gear)));
		FFactoryScene GearScene;
		BuildFactoryScene(Gears, 100.0f, GearScene);
		TestEqual(TEXT("An assembler"), GearScene.Get(ELayer::Assembler).Num(), 1);
		TestEqual(TEXT("An arrow for the belt and the assembler"), GearScene.Get(ELayer::Arrow).Num(), 2);
		TestEqual(TEXT("A gear item"), GearScene.Get(ELayer::GearItem).Num(), 1);
		TestEqual(TEXT("And no other item"), GearScene.Get(ELayer::OreItem).Num() + GearScene.Get(ELayer::PlateItem).Num(), 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
