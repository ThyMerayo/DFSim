// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#include "DFSimLoopbackNetwork.h"
#include "DFSimSubsystem.h"
#include "Testing/ToySimulation.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_SUBSYSTEM_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace DFSim::Tests
{
	// Several subsystems in one process, joined by a loopback network. Outside a world nothing ticks them, so the test
	// calls AdvanceSession itself, which is what a world tick does.
	struct FSubsystemPeers
	{
		FSubsystemPeers(int32 Count, uint32 FaultPeer = 0xffffffffu, uint32 FaultTick = FToySimulation::NoFault)
		{
			Network = MakeShared<FDFSimLoopbackNetwork>();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Subsystems.Add(TStrongObjectPtr<UDFSimSubsystem>(NewObject<UDFSimSubsystem>(GetTransientPackage())));
				FLockstepConfig Config;
				Config.PlayerCount = static_cast<uint16>(Count);
				Config.LocalPlayer = static_cast<uint16>(Index);
				Config.InputDelay = 3;
				Config.ChecksumInterval = 10;
				Config.TickRate = 60;
				Config.Seed = 5;

				TUniquePtr<FToySimulation> Sim = MakeUnique<FToySimulation>(5);
				if (static_cast<uint32>(Index) == FaultPeer)
				{
					Sim->FaultTick = FaultTick;
				}
				const bool bStarted = Subsystems[Index]->StartSession(Config, MoveTemp(Sim), Network->AddPeer(Config.LocalPlayer, *Subsystems[Index]));
				bAllStarted &= bStarted;
			}
		}

		// One frame at 60 fps for everyone, then the network delivers
		void Frame()
		{
			for (const TStrongObjectPtr<UDFSimSubsystem>& Subsystem : Subsystems)
			{
				Subsystem->AdvanceSession(1.0 / 60.0);
			}
			Refused += Network->Deliver();
		}

		TSharedPtr<FDFSimLoopbackNetwork> Network;
		TArray<TStrongObjectPtr<UDFSimSubsystem>> Subsystems;
		bool bAllStarted = true;
		int32 Refused = 0;
	};
} // namespace DFSim::Tests

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimSubsystemSessionTest, "DFSim.Runtime.Subsystem.Session", DFSIM_SUBSYSTEM_TEST_FLAGS)

bool FDFSimSubsystemSessionTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSim::Tests;

	// Without a session everything is refused, not crashed on
	UDFSimSubsystem* Idle = NewObject<UDFSimSubsystem>(GetTransientPackage());
	TStrongObjectPtr<UDFSimSubsystem> KeepIdle(Idle);
	TestFalse(TEXT("No session"), Idle->IsSessionRunning());
	TestFalse(TEXT("Cannot queue"), Idle->QueueCommand(FCommand()));
	const uint8 Garbage[] = { 1, 2, 3 };
	TestEqual(TEXT("Cannot receive"), Idle->ReceiveMessage(0, TConstArrayView<uint8>(Garbage)), EReceiveResult::Rejected);
	Idle->AdvanceSession(1.0);
	TestTrue(TEXT("Still no client"), Idle->GetClient() == nullptr);

	FSubsystemPeers Peers(3);
	TestTrue(TEXT("All sessions started"), Peers.bAllStarted);
	TestTrue(TEXT("Running"), Peers.Subsystems[0]->IsSessionRunning());

	// A second session is refused while one runs, and nonsense configurations never start
	// (on a network of their own, so the running game does not hear from them); each refusal is logged as a warning
	AddExpectedError(TEXT("Could not start a session: one is running already"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedError(TEXT("Could not start a session: no simulation, or a bad config"), EAutomationExpectedErrorFlags::Contains, 3);
	const TSharedRef<FDFSimLoopbackNetwork> Spare = MakeShared<FDFSimLoopbackNetwork>();
	FLockstepConfig Config;
	Config.PlayerCount = 3;
	TestFalse(TEXT("Already running"), Peers.Subsystems[0]->StartSession(Config, MakeUnique<FToySimulation>(5), Spare->AddPeer(0, *Peers.Subsystems[0])));
	Config.LocalPlayer = 3;
	TestFalse(TEXT("Local player outside the game"), Idle->StartSession(Config, MakeUnique<FToySimulation>(5), Spare->AddPeer(0, *Idle)));
	Config.LocalPlayer = 0;
	Config.TickRate = 0;
	TestFalse(TEXT("No tick rate"), Idle->StartSession(Config, MakeUnique<FToySimulation>(5), Spare->AddPeer(0, *Idle)));
	Config.TickRate = 30;
	TestFalse(TEXT("No simulation"), Idle->StartSession(Config, TUniquePtr<ISimulation>(), Spare->AddPeer(0, *Idle)));
	TestFalse(TEXT("Still idle"), Idle->IsSessionRunning());

	// Two seconds of game at 60 fps, with a command from each of two players
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		if (Frame == 30 || Frame == 31)
		{
			FCommand Command;
			Command.Type = 0;
			Command.Args[0] = Frame;
			Command.Args[1] = 1 << 16;
			TestTrue(TEXT("Queued"), Peers.Subsystems[Frame - 30]->QueueCommand(Command));
		}
		Peers.Frame();
	}

	TestEqual(TEXT("Nothing was refused"), Peers.Refused, 0);
	const FLockstepClient* First = Peers.Subsystems[0]->GetClient();
	// 60 fps at a tick rate of 60: a tick per frame, less the few the barrier made some peer wait for
	TestTrue(TEXT("About 120 ticks ran"), First->GetTick() > 100 && First->GetTick() <= 120);
	for (const TStrongObjectPtr<UDFSimSubsystem>& Subsystem : Peers.Subsystems)
	{
		const FLockstepClient& Client = *Subsystem->GetClient();
		TestFalse(TEXT("Not halted"), Client.IsHalted());
		TestTrue(TEXT("Peers run close together"), FMath::Abs(int32(Client.GetTick()) - int32(First->GetTick())) <= 4);
		TestTrue(TEXT("Checksums were exchanged and verified"), Client.GetDesyncDetector().VerifiedTick() >= 90);
		const uint32 Checks = FMath::Min(Client.GetReplay().Checksums.Num(), First->GetReplay().Checksums.Num());
		for (uint32 Index = 0; Index < Checks; ++Index)
		{
			TestEqual(TEXT("Same checksum"), Client.GetReplay().Checksums[Index], First->GetReplay().Checksums[Index]);
		}
		int32 Commands = 0;
		for (const FCommand& Command : Client.GetReplay().Commands)
		{
			Commands += Command.Type == 0 && (Command.Args[0] == 30 || Command.Args[0] == 31) ? 1 : 0;
		}
		TestEqual(TEXT("Both commands ran, once"), Commands, 2);
	}

	// Stopping releases the session and the simulation
	Peers.Subsystems[1]->StopSession();
	TestFalse(TEXT("Stopped"), Peers.Subsystems[1]->IsSessionRunning());
	TestTrue(TEXT("No simulation left"), Peers.Subsystems[1]->GetSimulation() == nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimSubsystemDesyncTest, "DFSim.Runtime.Subsystem.Desync", DFSIM_SUBSYSTEM_TEST_FLAGS)

bool FDFSimSubsystemDesyncTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSim::Tests;

	// Every peer logs the desync as an error, which is what makes it easy to find in a log
	AddExpectedError(TEXT("Desync: the peers disagree"), EAutomationExpectedErrorFlags::Contains, 3);

	// Peer 2 simulates something nobody sent on tick 25
	FSubsystemPeers Peers(3, 2, 25);
	TArray<int32> Events;
	Events.Init(0, 3);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Peers.Subsystems[Index]->OnDesync.AddLambda([&, Index](const FDesyncReport& Report) {
			++Events[Index];
			TestEqual(TEXT("At the checkpoint after the fault"), Report.TickCount, 30u);
		});
	}

	for (int32 Frame = 0; Frame < 200; ++Frame)
	{
		Peers.Frame();
	}

	for (int32 Index = 0; Index < 3; ++Index)
	{
		TestEqual(TEXT("The desync was announced once"), Events[Index], 1);
		// The announcement comes with the first report; the suspects firm up as the other hashes arrive
		const FDesyncReport& Report = Peers.Subsystems[Index]->GetClient()->GetDesyncDetector().GetReport();
		TestEqual(TEXT("One suspect"), Report.Suspects.Num(), 1);
		TestTrue(TEXT("Peer 2"), Report.Suspects.Contains(2));
		TestTrue(TEXT("The session halted"), Peers.Subsystems[Index]->GetClient()->IsHalted());
		TestTrue(TEXT("Soon after the fault"), Peers.Subsystems[Index]->GetClient()->GetTick() < 50);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
