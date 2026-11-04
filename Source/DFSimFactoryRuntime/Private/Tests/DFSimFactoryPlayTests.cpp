// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimFactoryBot.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_PLAY_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactoryPlayTest, "DFSim.FactoryRuntime.View.Play", DFSIM_PLAY_TEST_FLAGS)

namespace
{
	// A game of a bot's commands, each as another player's, one a tick; the factory it ends with
	void PlayBot(DFSim::FFactorySimulation& Sim, int32 Seed, int32 Commands, int32 Players)
	{
		FRandomStream Random(Seed);
		for (int32 Index = 0; Index < Commands; ++Index)
		{
			DFSim::FCommand Command = DFSimView::BotCommand(Sim, Random);
			Command.Player = static_cast<uint16>(Index % Players);
			Sim.Step(&Command, 1);
		}
	}
} // namespace

bool FDFSimFactoryPlayTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSimView;

	// Every building is marked with the color of the player who built it, and the colors repeat after MaxOwners players
	{
		FFactorySimulation Sim(4);
		const FCommand Builds[] = { PlaceCommand(2, 3, EBuilding::Belt, EDirection::East), PlaceCommand(4, 3, EBuilding::Belt, EDirection::East), PlaceCommand(6, 3, EBuilding::Chest, EDirection::East),
			PlaceCommand(8, 3, EBuilding::Chest, EDirection::East) };
		const uint16 Players[] = { 0, 1, static_cast<uint16>(MaxOwners + 1), 1 };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			FCommand Command = Builds[Index];
			Command.Player = Players[Index];
			Sim.Step(&Command, 1);
		}
		FFactoryScene Scene;
		BuildFactoryScene(Sim, 100.0f, Scene);
		TestEqual(TEXT("One mark for the first player"), Scene.Owners[0].Num(), 1);
		TestEqual(TEXT("Three for the second and the one that wraps onto it"), Scene.Owners[1].Num(), 3);
		int32 Marks = 0;
		for (const TArray<FTransform>& Owner : Scene.Owners)
		{
			Marks += Owner.Num();
		}
		TestEqual(TEXT("A mark for every building and nothing else"), Marks, Sim.CountBuildings());
		TestTrue(TEXT("The first mark is in its tile, above the buildings"), FMath::Abs(Scene.Owners[0][0].GetLocation().X - 250.0) < 50.0 && FMath::Abs(Scene.Owners[0][0].GetLocation().Y - 350.0) < 50.0
			&& Scene.Owners[0][0].GetLocation().Z > 80.0);

		// Taking a building down takes its mark
		FCommand Remove = RemoveCommand(2, 3);
		Sim.Step(&Remove, 1);
		BuildFactoryScene(Sim, 100.0f, Scene);
		TestEqual(TEXT("The first player's mark is gone"), Scene.Owners[0].Num(), 0);
	}

	// The bot: a lively game of valid commands, the same for the same seed, different for another
	{
		FFactorySimulation A(9);
		FFactorySimulation B(9);
		FFactorySimulation C(9);
		PlayBot(A, 5, 400, 3);
		PlayBot(B, 5, 400, 3);
		PlayBot(C, 6, 400, 3);
		TestEqual(TEXT("The same bot plays the same game"), A.Hash(), B.Hash());
		TestTrue(TEXT("Another bot plays another"), A.Hash() != C.Hash());
		TestTrue(TEXT("It builds"), A.GetPlaced() > 30);
		TestTrue(TEXT("It leaves a factory standing"), A.CountBuildings() > 15);
		TestTrue(TEXT("Some of what it asks is refused, which every peer does alike"), A.GetRefused() > 0);
		TestTrue(TEXT("And the ore moves"), A.GetMined() > 0);
	}

	// Several bots at once, as the peers of a game are: whoever's command comes first wins, and the result is still one factory
	{
		FFactorySimulation Sim(11);
		FRandomStream Randoms[3] = { FRandomStream(1), FRandomStream(2), FRandomStream(3) };
		for (int32 Index = 0; Index < 600; ++Index)
		{
			TArray<FCommand> Commands;
			for (int32 Player = 0; Player < 3; ++Player)
			{
				FCommand Command = BotCommand(Sim, Randoms[Player]);
				Command.Player = static_cast<uint16>(Player);
				Commands.Add(Command);
			}
			Sim.Step(Commands.GetData(), Commands.Num());
		}
		FFactoryScene Scene;
		BuildFactoryScene(Sim, 100.0f, Scene);
		TestTrue(TEXT("Every player has something standing"), Scene.Owners[0].Num() > 0 && Scene.Owners[1].Num() > 0 && Scene.Owners[2].Num() > 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
