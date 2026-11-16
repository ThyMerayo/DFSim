// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimFactoryScene.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_VIEW_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactorySceneTest, "DFSim.FactoryRuntime.View.Scene", DFSIM_VIEW_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactorySceneBoxesTest, "DFSim.FactoryRuntime.View.Boxes", DFSIM_VIEW_TEST_FLAGS)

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

	// The runtime indices of the base game's kinds and items
	const auto Kind = [](EBuilding Building) { return static_cast<uint32>(Building); };
	const auto Item = [](EItem Item) { return static_cast<uint32>(Item); };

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
	TestEqual(TEXT("No belts yet"), Empty.GetKind(Kind(EBuilding::Belt)).Num(), 0);
	TestEqual(TEXT("No items"), Empty.GetItem(Item(EItem::Ore)).Num() + Empty.GetItem(Item(EItem::Plate)).Num(), 0);
	TestTrue(TEXT("The first slab is at the first tile's center"), Empty.Get(ELayer::Ground)[0].GetLocation().Equals(FVector(50.0, 50.0, 2.0), 0.01));

	// A belt facing north in column 5, row 5, with an ore on it, and a belt facing east with a plate
	const FCommand Commands[] = { Place(5, 5, EBuilding::Belt, EDirection::North), Place(6, 5, EBuilding::Belt, EDirection::East), Place(8, 8, EBuilding::Furnace, EDirection::South),
		Place(9, 8, EBuilding::Chest, EDirection::East) };
	Sim.Step(Commands, UE_ARRAY_COUNT(Commands));
	TestTrue(TEXT("Ore on a belt"), Sim.Inject(5, 5, static_cast<uint32>(EItem::Ore)));
	TestTrue(TEXT("A plate on a belt"), Sim.Inject(6, 5, static_cast<uint32>(EItem::Plate)));

	FFactoryScene Scene;
	BuildFactoryScene(Sim, 100.0f, Scene);
	TestEqual(TEXT("Two belts"), Scene.GetKind(Kind(EBuilding::Belt)).Num(), 2);
	TestEqual(TEXT("An arrow for each belt and the furnace"), Scene.Get(ELayer::Arrow).Num(), 3);
	TestEqual(TEXT("A furnace"), Scene.GetKind(Kind(EBuilding::Furnace)).Num(), 1);
	TestEqual(TEXT("A chest"), Scene.GetKind(Kind(EBuilding::Chest)).Num(), 1);
	TestEqual(TEXT("An ore item"), Scene.GetItem(Item(EItem::Ore)).Num(), 1);
	TestEqual(TEXT("A plate item"), Scene.GetItem(Item(EItem::Plate)).Num(), 1);

	// Arrows sit a third of a tile ahead of the belt's middle: north is up the screen, east to the right
	const FVector NorthArrow = Scene.Get(ELayer::Arrow)[0].GetLocation();
	TestTrue(TEXT("North arrow"), FVector2D(NorthArrow.X, NorthArrow.Y).Equals(FVector2D(550.0, 520.0), 0.01));
	const FVector EastArrow = Scene.Get(ELayer::Arrow)[1].GetLocation();
	TestTrue(TEXT("East arrow"), FVector2D(EastArrow.X, EastArrow.Y).Equals(FVector2D(680.0, 550.0), 0.01));
	const FVector SouthArrow = Scene.Get(ELayer::Arrow)[2].GetLocation();
	TestTrue(TEXT("South arrow"), FVector2D(SouthArrow.X, SouthArrow.Y).Equals(FVector2D(850.0, 880.0), 0.01));
	TestTrue(TEXT("The ore item is on its belt"), FVector2D(Scene.GetItem(Item(EItem::Ore))[0].GetLocation()).Equals(FVector2D(550.0, 550.0), 0.01));

	// Everything scales with the tile size, and the same state gives the same scene
	FFactoryScene Big;
	BuildFactoryScene(Sim, 200.0f, Big);
	TestTrue(TEXT("Twice the tiles, twice the distance"), Big.GetKind(Kind(EBuilding::Furnace))[0].GetLocation().X > 1.99 * Scene.GetKind(Kind(EBuilding::Furnace))[0].GetLocation().X);
	TestTrue(TEXT("And twice the size"), Big.GetKind(Kind(EBuilding::Furnace))[0].GetScale3D().X > 1.99 * Scene.GetKind(Kind(EBuilding::Furnace))[0].GetScale3D().X);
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
	for (int32 Index = 1; Index < Scene.Kinds.Num(); ++Index)
	{
		bSame &= Again.GetKind(static_cast<uint32>(Index)).Num() == Scene.GetKind(static_cast<uint32>(Index)).Num();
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
	TestEqual(TEXT("One belt left"), After.GetKind(Kind(EBuilding::Belt)).Num(), 1);
	TestEqual(TEXT("And its ore went with the other"), After.GetItem(Item(EItem::Ore)).Num(), 0);

	// An assembler is a layer of its own with an arrow, and a gear on a belt is drawn as one
	{
		FFactorySimulation Gears(1);
		const FCommand Builds[] = { Place(5, 5, EBuilding::Belt, EDirection::East), Place(6, 5, EBuilding::Assembler, EDirection::East) };
		Gears.Step(Builds, UE_ARRAY_COUNT(Builds));
		TestTrue(TEXT("A gear on a belt"), Gears.Inject(5, 5, static_cast<uint32>(EItem::Gear)));
		FFactoryScene GearScene;
		BuildFactoryScene(Gears, 100.0f, GearScene);
		TestEqual(TEXT("An assembler"), GearScene.GetKind(Kind(EBuilding::Assembler)).Num(), 1);
		TestEqual(TEXT("An arrow for the belt and the assembler"), GearScene.Get(ELayer::Arrow).Num(), 2);
		TestEqual(TEXT("A gear item"), GearScene.GetItem(Item(EItem::Gear)).Num(), 1);
		TestEqual(TEXT("And no other item"), GearScene.GetItem(Item(EItem::Ore)).Num() + GearScene.GetItem(Item(EItem::Plate)).Num(), 0);
	}

	// A kind with a mesh is drawn as the mesh, at the size of a tile on the ground and turned the way the structure faces, and its arrow and its items go on top of
	// it, wherever its top is
	{
		FFactorySimulation Meshes(1);
		const FCommand Builds[] = { Place(5, 5, EBuilding::Belt, EDirection::North), Place(6, 5, EBuilding::Belt, EDirection::West), Place(8, 8, EBuilding::Furnace, EDirection::East) };
		Meshes.Step(Builds, UE_ARRAY_COUNT(Builds));
		TestTrue(TEXT("An ore on the first belt"), Meshes.Inject(5, 5, Item(EItem::Ore)));

		TArray<FKindLook> Looks = MakeKindLooks(Meshes.GetContent());
		TestTrue(TEXT("The belt arrow follows from its machine, a store has none"), Looks[Kind(EBuilding::Belt)].bArrow && !Looks[Kind(EBuilding::Chest)].bArrow);
		TestTrue(TEXT("Only what hands on without working a recipe shows its item"), Looks[Kind(EBuilding::Belt)].bShowsItem && !Looks[Kind(EBuilding::Furnace)].bShowsItem);
		TestTrue(TEXT("A chest fills"), Looks[Kind(EBuilding::Chest)].bFills);
		Looks[Kind(EBuilding::Belt)].bBlock = false;
		Looks[Kind(EBuilding::Belt)].Top = 20.0f;

		FFactoryScene MeshScene;
		BuildFactoryScene(Meshes, 200.0f, Looks, MeshScene);
		TestEqual(TEXT("Two belts"), MeshScene.GetKind(Kind(EBuilding::Belt)).Num(), 2);
		const FTransform& North = MeshScene.GetKind(Kind(EBuilding::Belt))[0];
		TestTrue(TEXT("On the ground in the middle of its tile"), North.GetLocation().Equals(FVector(1100.0, 1100.0, 0.0), 0.01));
		TestTrue(TEXT("At the size of a tile, which is twice the mesh here"), North.GetScale3D().Equals(FVector(2.0), 0.01));
		TestTrue(TEXT("North is up the screen, a quarter turn the other way from south"), FMath::IsNearlyEqual(FRotator(North.GetRotation()).Yaw, -90.0f, 0.01f));
		TestTrue(TEXT("Facing west is half a turn"), FMath::IsNearlyEqual(FMath::Abs(FRotator(MeshScene.GetKind(Kind(EBuilding::Belt))[1].GetRotation()).Yaw), 180.0f, 0.01f));
		TestTrue(TEXT("The item follows the top: 20 percent of 200 is 40 units, and the item is 13 percent of a tile above it"),
			FMath::IsNearlyEqual(static_cast<float>(MeshScene.GetItem(Item(EItem::Ore))[0].GetLocation().Z), 40.0f + 26.0f, 0.01f));
		TestTrue(TEXT("The arrow is just above the top"), FMath::IsNearlyEqual(static_cast<float>(MeshScene.Get(ELayer::Arrow)[0].GetLocation().Z), 40.0f + 4.0f, 0.01f));
		TestEqual(TEXT("Blocks of the other kinds are still drawn as blocks"), MeshScene.GetKind(Kind(EBuilding::Furnace)).Num(), 1);
		TestTrue(TEXT("A furnace is a box, not at scale one"), MeshScene.GetKind(Kind(EBuilding::Furnace))[0].GetScale3D().Equals(FVector(1.8, 1.8, 1.6), 0.01));
		TestEqual(TEXT("A number that is no kind has nothing"), MeshScene.GetKind(99).Num(), 0);
	}

	// A store drawn as a mesh shows how full it is with a gauge on top, since a mesh cannot grow as a block does
	{
		FFactorySimulation Stores(1);
		const FCommand Builds[] = { Place(10, 10, EBuilding::Chest, EDirection::North), Place(9, 10, EBuilding::Belt, EDirection::East) };
		Stores.Step(Builds, UE_ARRAY_COUNT(Builds));
		TArray<FKindLook> Looks = MakeKindLooks(Stores.GetContent());
		Looks[Kind(EBuilding::Chest)].bBlock = false;
		Looks[Kind(EBuilding::Chest)].Top = 44.0f;

		FFactoryScene EmptyChest;
		BuildFactoryScene(Stores, 200.0f, Looks, EmptyChest);
		TestEqual(TEXT("An empty chest has no gauge"), EmptyChest.Get(ELayer::Gauge).Num(), 0);
		TestEqual(TEXT("The chest is the mesh"), EmptyChest.GetKind(Kind(EBuilding::Chest)).Num(), 1);

		TestTrue(TEXT("An ore on the belt that faces the chest"), Stores.Inject(9, 10, Item(EItem::Ore)));
		for (int32 Tick = 0; Tick < 20; ++Tick)
		{
			Stores.Step(Builds, 0);
		}
		FFactoryScene Filled;
		BuildFactoryScene(Stores, 200.0f, Looks, Filled);
		TestEqual(TEXT("A chest with something in it has a gauge"), Filled.Get(ELayer::Gauge).Num(), 1);
		if (Filled.Get(ELayer::Gauge).Num() == 1)
		{
			TestTrue(TEXT("Just above the top: 44 percent of 200 and 3 percent more"), FMath::IsNearlyEqual(static_cast<float>(Filled.Get(ELayer::Gauge)[0].GetLocation().Z), 88.0f + 6.0f, 0.01f));
		}
	}
	return true;
}

bool FDFSimFactorySceneBoxesTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSimView;

	// The base game's kinds and a chest 3 wide, 2 deep and 2 tall, which is kind 6
	FContent Content = FContent::MakeBase();
	FStructureDef Wide;
	Wide.Id = 7;
	Wide.Machine = Content.GetDef(static_cast<uint32>(EBuilding::Chest)).Machine;
	Wide.Width = 3;
	Wide.Depth = 2;
	Wide.Height = 2;
	(void)Content.AddKind(Wide);
	constexpr uint32 WideKind = 7;

	const auto Place = [](int32 X, int32 Y, int32 Kind, EDirection Direction) {
		FCommand Command;
		Command.Type = static_cast<uint16>(EFactoryCommand::Place);
		Command.Args[0] = X;
		Command.Args[1] = Y;
		Command.Args[2] = Kind;
		Command.Args[3] = static_cast<int32>(Direction);
		return Command;
	};
	FFactorySimulation Sim(1, Content);
	const FCommand Builds[] = { Place(4, 4, WideKind, EDirection::East), Place(10, 10, WideKind, EDirection::North), Place(3, 4, static_cast<int32>(EBuilding::Belt), EDirection::East) };
	Sim.Step(Builds, UE_ARRAY_COUNT(Builds));
	TestEqual(TEXT("Both chests and the belt stand"), static_cast<int32>(Sim.GetPlaced()), 3);

	// One block for each structure, whatever its size, over the whole of its box: a chest facing east covers 3 columns and 2 rows, a quarter turn swaps them, and
	// the height scales with the kind's height in cells
	TArray<FKindLook> Looks = MakeKindLooks(Content);
	FFactoryScene Scene;
	BuildFactoryScene(Sim, 100.0f, Looks, Scene);
	TestEqual(TEXT("The two chests are two blocks, not twelve"), Scene.GetKind(WideKind).Num(), 2);
	TestEqual(TEXT("A mark of its owner on each of the three structures"), [&Scene] {
		int32 Marks = 0;
		for (const TArray<FTransform>& Owner : Scene.Owners)
		{
			Marks += Owner.Num();
		}
		return Marks;
	}(), 3);
	if (Scene.GetKind(WideKind).Num() == 2)
	{
		const FTransform& East = Scene.GetKind(WideKind)[0];
		TestTrue(TEXT("The east chest is in the middle of its box, at the height of its middle"), East.GetLocation().Equals(FVector(550.0, 500.0, 80.0), 0.01));
		TestTrue(TEXT("Its block is a share of the box, 2 cells tall"), East.GetScale3D().Equals(FVector(2.7, 1.8, 1.6), 0.01));
		const FTransform& North = Scene.GetKind(WideKind)[1];
		TestTrue(TEXT("The north chest has its width and depth swapped"), North.GetLocation().Equals(FVector(1100.0, 1150.0, 80.0), 0.01) && North.GetScale3D().Equals(FVector(1.8, 2.7, 1.6), 0.01));

		// The ghost is where the structure would stand: the same transform as the built one, for the same box
		const FStructureDef& Def = Content.GetDef(WideKind);
		TestTrue(TEXT("The ghost of the east chest is the chest"), GhostTransform(Looks[WideKind], Def, Sim.BoxFor(4, 4, WideKind, 0), EDirection::East, 100.0f).Equals(East, 0.01f));
		TestTrue(TEXT("And so is the turned one"), GhostTransform(Looks[WideKind], Def, Sim.BoxFor(10, 10, WideKind, 1), EDirection::North, 100.0f).Equals(North, 0.01f));
		TestTrue(TEXT("A ghost somewhere else is somewhere else"), GhostTransform(Looks[WideKind], Def, Sim.BoxFor(20, 20, WideKind, 0), EDirection::East, 100.0f).GetLocation().Equals(FVector(2150.0, 2100.0, 80.0), 0.01));
	}

	// A mesh is stretched along and across the way it faces to the kind's width and depth, and turned with it (the box already says which of the sides that is)
	Looks[WideKind].bBlock = false;
	FFactoryScene Meshes;
	BuildFactoryScene(Sim, 100.0f, Looks, Meshes);
	if (Meshes.GetKind(WideKind).Num() == 2)
	{
		const FTransform& East = Meshes.GetKind(WideKind)[0];
		TestTrue(TEXT("The mesh of the east chest is on the ground in the middle of its box"), East.GetLocation().Equals(FVector(550.0, 500.0, 0.0), 0.01));
		TestTrue(TEXT("At 3 by 2 by 2 tiles of mesh"), East.GetScale3D().Equals(FVector(3.0, 2.0, 2.0), 0.01));
		const FTransform& North = Meshes.GetKind(WideKind)[1];
		TestTrue(TEXT("A quarter turn turns the mesh and its scale stays along the facing"), North.GetScale3D().Equals(FVector(3.0, 2.0, 2.0), 0.01) && FMath::IsNearlyEqual(FRotator(North.GetRotation()).Yaw, -90.0f, 0.01f));
		TestTrue(TEXT("In the middle of the turned box"), North.GetLocation().Equals(FVector(1100.0, 1150.0, 0.0), 0.01));
	}

	// The belt that hands on to the chest is still one cell
	TestEqual(TEXT("The belt is one block"), Scene.GetKind(static_cast<uint32>(EBuilding::Belt)).Num(), 1);
	TestEqual(TEXT("With one arrow"), Scene.Get(ELayer::Arrow).Num(), 1);
	TestEqual(TEXT("And the ground is a slab for every cell, as ever"), Scene.Get(ELayer::Ground).Num(), FFactorySimulation::TileCount);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
