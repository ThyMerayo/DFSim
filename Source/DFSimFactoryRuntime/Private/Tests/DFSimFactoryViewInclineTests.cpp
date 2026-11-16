// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimFactoryInput.h"
#include "DFSimFactoryScene.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactoryViewInclineTest, "DFSim.FactoryRuntime.View.Incline", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDFSimFactoryViewInclineTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSimView;

	// The base game's content with an incline: two cells long and two levels tall, in on the west face at the bottom and out on the east face a level up
	FContent Content = FContent::MakeBase();
	FStructureDef Incline;
	Incline.Id = 6;
	Incline.Machine = Content.GetDef(static_cast<uint32>(EBuilding::Belt)).Machine;
	Incline.Width = 2;
	Incline.Height = 2;
	Incline.bHanging = true;
	Incline.NumPorts = 2;
	Incline.Ports[0].Direction = static_cast<uint8>(EPortDirection::West);
	Incline.Ports[1].X = 1;
	Incline.Ports[1].Level = 1;
	Incline.Ports[1].Direction = static_cast<uint8>(EPortDirection::East);
	Incline.Ports[1].bOutput = true;
	const int32 InclineKind = Content.AddKind(Incline);
	const int32 Belt = static_cast<int32>(EBuilding::Belt);
	const int32 Chest = static_cast<int32>(EBuilding::Chest);
	const int32 East = static_cast<int32>(EDirection::East);

	FFactorySimulation Sim(1, Content, FTerrain(FFactorySimulation::Width, FFactorySimulation::Height));
	TestTrue(TEXT("An incline on the ground"), Sim.Apply(PlaceCommand(4, 4, static_cast<EBuilding>(InclineKind), EDirection::East, 0)) == EFactoryResult::Done);

	// A click on the ground cell past its top places a belt at the level the incline hands on at, where it is held. Other cells, and kinds that do not hang, are on the ground.
	TestEqual(TEXT("Past the top of the incline the belt goes up a level"), PlaceLevelAt(Sim, 6, 4, Belt, East, false, 0), 1);
	TestEqual(TEXT("Before the foot of it, on the ground"), PlaceLevelAt(Sim, 3, 4, Belt, East, false, 0), 0);
	TestEqual(TEXT("Away from it, on the ground"), PlaceLevelAt(Sim, 12, 10, Belt, East, false, 0), 0);
	TestEqual(TEXT("A chest cannot hang, so it is aimed at the ground"), PlaceLevelAt(Sim, 6, 4, Chest, East, false, 0), 0);
	TestEqual(TEXT("A surface that is aimed at is where it goes, whatever hangs"), PlaceLevelAt(Sim, 6, 4, Belt, East, true, 3), 3);

	// The command a click makes is the simulation's to allow, and builds the belt there
	TestTrue(TEXT("The belt past the top"), Sim.Apply(PlaceCommand(6, 4, EBuilding::Belt, EDirection::East, PlaceLevelAt(Sim, 6, 4, Belt, East, false, 0))) == EFactoryResult::Done);
	TestEqual(TEXT("A level up"), static_cast<int32>(Sim.GetTile(6, 4, 1).Building), Belt);
	TestEqual(TEXT("And the next one along"), PlaceLevelAt(Sim, 7, 4, Belt, East, false, 0), 1);

	// What an incline carries is drawn along it: in the middle of its run, half a level up, on the top of the belt
	TestTrue(TEXT("Ore on the incline"), Sim.Inject(4, 4, static_cast<uint32>(EItem::Ore), 0));
	FFactoryScene Scene;
	BuildFactoryScene(Sim, 100.0f, Scene);
	TestEqual(TEXT("The incline is drawn once, over its whole box"), Scene.GetKind(static_cast<uint32>(InclineKind)).Num(), 1);
	if (TestEqual(TEXT("And the ore on it"), Scene.GetItem(static_cast<uint32>(EItem::Ore)).Num(), 1))
	{
		// Half a level and the belt's 8 units, and the 13 the item floats above what it is on
		TestEqual(TEXT("At the height of the middle of the slope"), static_cast<float>(Scene.GetItem(static_cast<uint32>(EItem::Ore))[0].GetLocation().Z), 71.0f);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
