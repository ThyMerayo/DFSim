// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimFactoryInput.h"
#include "DFSimPendingPlacements.h"
#include "Lockstep/LockstepClient.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimPendingPlacementsTest, "DFSim.FactoryRuntime.View.Pending", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDFSimPendingPlacementsTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSimView;

	// The list: kept until the simulation has run past the tick of the command
	{
		FPendingPlacements Pending;
		FPendingPlacement First;
		First.ExecuteTick = 10;
		FPendingPlacement Second;
		Second.ExecuteTick = 12;
		Pending.Add(First);
		Pending.Add(Second);
		TestEqual(TEXT("Two on their way"), Pending.Get().Num(), 2);
		Pending.Settle(10);
		TestEqual(TEXT("At the tick of the first, which has not run yet, both stay"), Pending.Get().Num(), 2);
		Pending.Settle(11);
		TestEqual(TEXT("One tick later the first has run"), Pending.Get().Num(), 1);
		TestEqual(TEXT("And the second is the one left"), Pending.Get()[0].ExecuteTick, 12u);
		Pending.Settle(13);
		TestEqual(TEXT("Then neither"), Pending.Get().Num(), 0);

		FPendingPlacement Many;
		Many.ExecuteTick = 100;
		for (int32 Index = 0; Index < FPendingPlacements::MaxPending + 5; ++Index)
		{
			Many.X = Index;
			Pending.Add(Many);
		}
		TestEqual(TEXT("No more than the most are kept"), Pending.Get().Num(), FPendingPlacements::MaxPending);
		TestEqual(TEXT("The oldest are the ones forgotten"), Pending.Get()[0].X, 5);
		Pending.Reset();
		TestEqual(TEXT("Reset forgets all"), Pending.Get().Num(), 0);
	}

	// The tick the view gives a click is the one the command runs at: from a real client, the structure stands when the simulation has run past ExecuteTick, and not
	// a tick before, which is when the pending placement is dropped
	for (const uint32 InputDelay : { 1u, 3u, 5u })
	{
		FFactorySimulation Sim(1, FContent::MakeBase(), FTerrain(FFactorySimulation::Width, FFactorySimulation::Height));
		FLockstepConfig Config;
		Config.InputDelay = InputDelay;
		Config.TickRate = 60;
		Config.SimVersion = FFactorySimulation::Version;
		FLockstepClient Client(Config, Sim);
		TArray<TArray<uint8>> Outgoing;
		const uint64 Frame = 1000000 / 60 + 1;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			(void)Client.Advance(Frame, Outgoing);
		}

		FPendingPlacements Pending;
		FPendingPlacement Click;
		Click.X = 6;
		Click.Y = 7;
		Click.Kind = static_cast<uint32>(EBuilding::Chest);
		TestTrue(TEXT("The click is queued"), Client.QueueCommand(PlaceCommand(Click.X, Click.Y, EBuilding::Chest, Click.Direction, Click.Level)));
		Click.ExecuteTick = Client.GetNextIssue();
		Pending.Add(Click);

		int32 BuiltAt = -1;
		for (int32 Index = 0; Index < 20 && BuiltAt < 0; ++Index)
		{
			(void)Client.Advance(Frame, Outgoing);
			Pending.Settle(Client.GetTick());
			const bool bBuilt = Sim.GetTile(Click.X, Click.Y).Building == Click.Kind;
			TestEqual(*FString::Printf(TEXT("Delay %u: the ghost goes the tick the structure stands, at tick %u"), InputDelay, Client.GetTick()), Pending.Get().Num() == 0, bBuilt);
			if (bBuilt)
			{
				BuiltAt = static_cast<int32>(Client.GetTick());
			}
		}
		TestEqual(*FString::Printf(TEXT("Delay %u: built once the simulation has run the tick of the command"), InputDelay), BuiltAt, static_cast<int32>(Click.ExecuteTick) + 1);
	}

	// A command the simulation refuses leaves nothing: it is dropped at the same tick, and the world shows no structure
	{
		FFactorySimulation Sim(1, FContent::MakeBase(), FTerrain(FFactorySimulation::Width, FFactorySimulation::Height));
		FLockstepConfig Config;
		Config.InputDelay = 2;
		Config.TickRate = 60;
		Config.SimVersion = FFactorySimulation::Version;
		FLockstepClient Client(Config, Sim);
		TArray<TArray<uint8>> Outgoing;
		const uint64 Frame = 1000000 / 60 + 1;
		(void)Client.Advance(Frame, Outgoing);
		TestTrue(TEXT("A miner where there is no ore is queued"), Client.QueueCommand(PlaceCommand(0, 0, EBuilding::Miner, EDirection::East, 0)));
		FPendingPlacements Pending;
		FPendingPlacement Click;
		Click.Kind = static_cast<uint32>(EBuilding::Miner);
		Click.ExecuteTick = Client.GetNextIssue();
		Pending.Add(Click);
		for (int32 Index = 0; Index < 10; ++Index)
		{
			(void)Client.Advance(Frame, Outgoing);
		}
		Pending.Settle(Client.GetTick());
		TestEqual(TEXT("Nothing is on its way any more"), Pending.Get().Num(), 0);
		TestEqual(TEXT("And nothing was built"), static_cast<int32>(Sim.GetTile(0, 0).Building), 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
