// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimLateJoin.h"
#include "DFSimRelay.h"
#include "Lockstep/InputMessage.h"
#include "Lockstep/LockstepClient.h"
#include "Lockstep/MessageHeader.h"
#include "Snapshot/BlobTransfer.h"
#include "Testing/ToySimulation.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_LATEJOIN_GAME_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace DFSim::Tests
{
	struct FCountingPort : IDFSimRelayPort
	{
		virtual void Deliver(uint16 From, TConstArrayView<uint8> Message) override { Received.Add({ From, TArray<uint8>(Message.GetData(), Message.Num()) }); }

		TArray<FRelayedMessage> Received;
	};

	TArray<uint8> EmptyInput(uint16 Player, uint32 Tick)
	{
		FInputMessage Message;
		Message.Player = Player;
		Message.Tick = Tick;
		FByteWriter Wire;
		FMessageHeader::Write(Wire, EMessageType::Input);
		(void)Message.Write(Wire);
		return Wire.Bytes;
	}

	TArray<uint8> Checksum(uint16 Player, uint32 TickCount)
	{
		FChecksumMessage Message;
		Message.Player = Player;
		Message.TickCount = TickCount;
		Message.Hash = 5;
		FByteWriter Wire;
		FMessageHeader::Write(Wire, EMessageType::Checksum);
		Message.Write(Wire);
		return Wire.Bytes;
	}

	// A relay port that is a real client: what the relay delivers goes into it
	struct FClientPort : IDFSimRelayPort
	{
		virtual void Deliver(uint16 From, TConstArrayView<uint8> Message) override
		{
			if (Client != nullptr)
			{
				const EReceiveResult Result = Client->Receive(From, Message.GetData(), Message.Num());
				Refused += Result != EReceiveResult::Accepted && Result != EReceiveResult::Stale ? 1 : 0;
			}
		}

		FLockstepClient* Client = nullptr;
		int32 Refused = 0;
	};

	// Three seats, two players at the start; the host is seat 0 and relays, as the network subsystem does
	struct FGame
	{
		static constexpr uint32 Delay = 3;
		static constexpr uint32 Interval = 10;
		static constexpr uint64 Seed = 7;
		static constexpr uint64 FrameMicros = 16'667;

		FGame() : Relay(3, Delay)
		{
			for (int32 Seat = 0; Seat < 3; ++Seat)
			{
				Ports.Add(MakeUnique<FClientPort>());
				Sims.Add(nullptr);
				Clients.Add(nullptr);
			}
			for (int32 Seat = 0; Seat < 2; ++Seat)
			{
				Sims[Seat] = MakeUnique<FToySimulation>(Seed);
				Clients[Seat] = MakeUnique<FLockstepClient>(Config(static_cast<uint16>(Seat)), *Sims[Seat]);
				Ports[Seat]->Client = Clients[Seat].Get();
				const int32 Joined = Relay.Join(*Ports[Seat]);
				bSeated &= Joined == Seat;
			}
			// Nobody plays seat 2
			for (int32 Seat = 0; Seat < 2; ++Seat)
			{
				Clients[Seat]->SetPlayerActive(2, false);
			}
		}

		static FLockstepConfig Config(uint16 Player)
		{
			FLockstepConfig Config;
			Config.PlayerCount = 3;
			Config.LocalPlayer = Player;
			Config.InputDelay = Delay;
			Config.ChecksumInterval = Interval;
			Config.TickRate = 60;
			Config.MaxCatchUp = 4;
			Config.Seed = Seed;
			Config.SimVersion = FToySim::Version;
			return Config;
		}

		// One frame for every client that plays; the host relays what they send and plays the empty seats
		void Frame()
		{
			for (int32 Seat = 0; Seat < 3; ++Seat)
			{
				if (Clients[Seat] == nullptr || !Relay.IsOccupied(static_cast<uint16>(Seat)))
				{
					continue;
				}
				TArray<TArray<uint8>> Out;
				(void)Clients[Seat]->Advance(FrameMicros, Out);
				for (const TArray<uint8>& Message : Out)
				{
					Dropped += Relay.Forward(static_cast<uint16>(Seat), Message) != ERelayResult::Forwarded ? 1 : 0;
				}
			}
			Relay.ProxyEmpty(Clients[0]->GetNextIssue() - 1);
			Relay.PruneBefore(Clients[0]->GetTick());
		}

		int32 TotalRefused() const
		{
			int32 Total = 0;
			for (const TUniquePtr<FClientPort>& Port : Ports)
			{
				Total += Port->Refused;
			}
			return Total;
		}

		FDFSimRelay Relay;
		TArray<TUniquePtr<FClientPort>> Ports;
		TArray<TUniquePtr<FToySimulation>> Sims;
		TArray<TUniquePtr<FLockstepClient>> Clients;
		int32 Dropped = 0;
		bool bSeated = true;
	};
} // namespace DFSim::Tests

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimRelaySeatsTest, "DFSim.Runtime.Relay.Seats", DFSIM_LATEJOIN_GAME_FLAGS)

bool FDFSimRelaySeatsTest::RunTest(const FString& Parameters)
{
	using namespace DFSim::Tests;

	FCountingPort Ports[3];
	FDFSimRelay Relay(3, 4);
	TestEqual(TEXT("Three seats"), Relay.NumSeats(), 3);
	TestEqual(TEXT("Seat 0"), Relay.Join(Ports[0]), 0);
	TestEqual(TEXT("Seat 1"), Relay.Join(Ports[1]), 1);
	TestFalse(TEXT("Seat 2 is empty"), Relay.IsOccupied(2));
	TestEqual(TEXT("The first tick with input is the delay"), Relay.GetNextExpected(2), 4u);

	// The host sends the empty seat's empty input for every tick it asks for, once
	TestEqual(TEXT("Ticks 4 to 7"), Relay.ProxyEmpty(7), 4);
	TestEqual(TEXT("Nothing left to send"), Relay.ProxyEmpty(7), 0);
	TestEqual(TEXT("Next is 8"), Relay.GetNextExpected(2), 8u);
	TestEqual(TEXT("Player 0 got them"), Ports[0].Received.Num(), 4);
	TestEqual(TEXT("Player 1 got them"), Ports[1].Received.Num(), 4);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FRelayedMessage& Message = Ports[0].Received[Index];
		TestEqual(TEXT("From the empty seat"), int32(Message.From), 2);
		TestTrue(TEXT("Exactly the empty input"), Message.Bytes == EmptyInput(2, 4 + Index));
	}
	TestEqual(TEXT("Occupied seats are not played for"), Relay.GetNextExpected(0), 4u);

	// A real input moves the seat's expectation on, so a replacement continues where it left off
	TestEqual(TEXT("A real input"), Relay.Forward(0, EmptyInput(0, 5)), ERelayResult::Forwarded);
	TestEqual(TEXT("Seat 0 is at 6"), Relay.GetNextExpected(0), 6u);
	TestEqual(TEXT("Input for a tick before is no step back"), Relay.Forward(0, EmptyInput(0, 4)), ERelayResult::Forwarded);
	TestEqual(TEXT("Still 6"), Relay.GetNextExpected(0), 6u);

	// A seat that is left becomes the host's to play from the tick after its last
	Relay.Leave(1);
	TestEqual(TEXT("Seat 1 expects tick 4"), Relay.GetNextExpected(1), 4u);
	TestEqual(TEXT("Ticks 4 to 9 for seat 1, 8 and 9 for seat 2"), Relay.ProxyEmpty(9), 6 + 2);

	// The log: inputs from the tick on and checksums after it
	FDFSimRelay Fresh(2, 0);
	FCountingPort A;
	FCountingPort B;
	TestEqual(TEXT("Seat 0"), Fresh.Join(A), 0);
	TestEqual(TEXT("Seat 1"), Fresh.Join(B), 1);
	for (const uint32 Tick : { 3u, 5u, 6u, 9u })
	{
		TestEqual(TEXT("Forwarded"), Fresh.Forward(0, EmptyInput(0, Tick)), ERelayResult::Forwarded);
	}
	for (const uint32 TickCount : { 5u, 6u, 10u })
	{
		TestEqual(TEXT("Forwarded"), Fresh.Forward(1, Checksum(1, TickCount)), ERelayResult::Forwarded);
	}
	TestEqual(TEXT("Everything is logged"), Fresh.NumLogged(), 7);
	TestEqual(TEXT("Rejected messages are not"), Fresh.Forward(0, EmptyInput(1, 20)), ERelayResult::WrongSender);
	TestEqual(TEXT("Still 7"), Fresh.NumLogged(), 7);

	TArray<FRelayedMessage> Log;
	Fresh.CollectLog(6, Log);
	// Inputs 6 and 9, checksum 10: the checksum of tick count 6 is for the state the snapshot already has
	TestEqual(TEXT("Three messages"), Log.Num(), 3);
	TestTrue(TEXT("In order, input 6"), Log.Num() == 3 && Log[0].Bytes == EmptyInput(0, 6));
	TestTrue(TEXT("Input 9"), Log.Num() == 3 && Log[1].Bytes == EmptyInput(0, 9));
	TestTrue(TEXT("Checksum 10"), Log.Num() == 3 && Log[2].Bytes == Checksum(1, 10) && Log[2].From == 1);

	Fresh.PruneBefore(6);
	TestEqual(TEXT("What a joiner at 6 needs is kept"), Fresh.NumLogged(), 3);
	Fresh.PruneBefore(10);
	TestEqual(TEXT("Only the checksum after 10 would stay: none"), Fresh.NumLogged(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimLateJoinGameTest, "DFSim.Runtime.LateJoin.Game", DFSIM_LATEJOIN_GAME_FLAGS)

bool FDFSimLateJoinGameTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;
	using namespace DFSim::Tests;

	FGame Game;
	TestTrue(TEXT("Two players seated"), Game.bSeated);

	// Two players play on their own for a while, the host playing the empty seat
	for (int32 Frame = 0; Frame < 100; ++Frame)
	{
		Game.Frame();
	}
	TestTrue(TEXT("The game runs with an empty seat"), Game.Clients[0]->GetTick() > 90);
	TestEqual(TEXT("Nothing refused"), Game.TotalRefused() + Game.Dropped, 0);

	// A third player takes the seat
	FClientPort& NewPort = *Game.Ports[2];
	TestEqual(TEXT("The empty seat"), Game.Relay.Join(NewPort), 2);
	const FLateJoinBundle Bundle = MakeLateJoinBundle(Game.Relay, *Game.Sims[0], FToySim::Version, 2);
	TestEqual(TEXT("At the host's tick"), Bundle.Snapshot.Tick, Game.Clients[0]->GetTick());
	TestTrue(TEXT("Everybody plays now"), Bundle.Active.Num() == 3 && Bundle.Active[0] == 1 && Bundle.Active[1] == 1 && Bundle.Active[2] == 1);
	TestTrue(TEXT("It brings what was relayed for the ticks to come"), Bundle.Messages.Num() > 0);

	// Through bytes and chunks, as it is sent
	FByteWriter Writer;
	Bundle.Write(Writer);
	TArray<TArray<uint8>> Chunks;
	SplitBlob(Writer.Bytes, 700, Chunks);
	FBlobAssembler Assembler(Writer.Bytes.Num(), 1 << 20);
	uint32 Offset = 0;
	for (const TArray<uint8>& Chunk : Chunks)
	{
		TestTrue(TEXT("Chunk"), Assembler.Add(Offset, Chunk.GetData(), Chunk.Num()));
		Offset += Chunk.Num();
	}
	TestTrue(TEXT("All of it arrived"), Assembler.IsComplete());
	FByteReader Reader(Assembler.GetBytes());
	FLateJoinBundle Received;
	TestTrue(TEXT("It reads"), FLateJoinBundle::Read(Reader, Received));

	// A damaged bundle does not prime a client
	{
		FLateJoinBundle Spoofed = Received;
		Spoofed.Messages[0].Bytes[2] ^= 1;
		FToySimulation Sim(999);
		TestTrue(TEXT("The snapshot restores"), Spoofed.Snapshot.Restore(Sim, FToySim::Version));
		FLockstepClient Client(FGame::Config(2), Sim, FLateJoin{ Spoofed.Snapshot.Tick, Spoofed.NextIssue });
		TestFalse(TEXT("A message that is not from who it says"), Spoofed.Prime(Client));
	}

	// The new player starts from the snapshot, in a simulation that began as another game
	Game.Sims[2] = MakeUnique<FToySimulation>(999);
	TestTrue(TEXT("Restores"), Received.Snapshot.Restore(*Game.Sims[2], FToySim::Version));
	Game.Clients[2] = MakeUnique<FLockstepClient>(FGame::Config(2), *Game.Sims[2], FLateJoin{ Received.Snapshot.Tick, Received.NextIssue });
	TestTrue(TEXT("Catches up with the relayed messages"), Received.Prime(*Game.Clients[2]));
	NewPort.Client = Game.Clients[2].Get();
	Game.Clients[0]->SetPlayerActive(2, true);
	Game.Clients[1]->SetPlayerActive(2, true);
	TestEqual(TEXT("Starts at the snapshot"), Game.Clients[2]->GetTick(), Received.Snapshot.Tick);

	// All three play, the newcomer issuing a command that every peer must run exactly once
	for (int32 Frame = 0; Frame < 200; ++Frame)
	{
		if (Frame == 10)
		{
			FCommand Command;
			Command.Type = 0;
			Command.Args[0] = 777;
			Command.Args[1] = 1 << 16;
			TestTrue(TEXT("Queued"), Game.Clients[2]->QueueCommand(Command));
		}
		Game.Frame();
	}
	TestEqual(TEXT("Nothing refused or dropped"), Game.TotalRefused() + Game.Dropped, 0);
	const uint32 Tick0 = Game.Clients[0]->GetTick();
	for (int32 Seat = 0; Seat < 3; ++Seat)
	{
		const FLockstepClient& Client = *Game.Clients[Seat];
		TestFalse(TEXT("Nobody halted on a desync"), Client.IsHalted());
		TestTrue(TEXT("In step"), FMath::Abs(int32(Client.GetTick()) - int32(Tick0)) <= 5);
		// The detector compares the hashes of all three, the newcomer's after the snapshot included
		TestTrue(*FString::Printf(TEXT("Seat %d verified nearly to the end"), Seat), Client.GetDesyncDetector().VerifiedTick() + 40 >= Tick0);
	}
	TestTrue(TEXT("It ran long after the join"), Tick0 > Received.Snapshot.Tick + 150);
	TestEqual(TEXT("The newcomer has no replay from tick zero"), Game.Clients[2]->GetReplay().TickCount, 0u);

	int32 Found = 0;
	for (const FCommand& Command : Game.Clients[0]->GetReplay().Commands)
	{
		if (Command.Args[0] == 777)
		{
			++Found;
			TestEqual(TEXT("As the newcomer's"), int32(Command.Player), 2);
		}
	}
	TestEqual(TEXT("Run exactly once"), Found, 1);

	// A player leaves: the host plays the seat and the game does not wait
	const uint32 TickBefore = Game.Clients[0]->GetTick();
	const uint32 VerifiedBefore = Game.Clients[0]->GetDesyncDetector().VerifiedTick();
	Game.Relay.Leave(1);
	Game.Ports[1]->Client = nullptr;
	Game.Clients[0]->SetPlayerActive(1, false);
	Game.Clients[2]->SetPlayerActive(1, false);
	for (int32 Frame = 0; Frame < 150; ++Frame)
	{
		Game.Frame();
	}
	TestTrue(TEXT("The game went on"), Game.Clients[0]->GetTick() > TickBefore + 120 && Game.Clients[2]->GetTick() > TickBefore + 120);
	TestTrue(TEXT("The two left keep verifying each other"), Game.Clients[0]->GetDesyncDetector().VerifiedTick() > VerifiedBefore + 100);
	TestFalse(TEXT("No desync"), Game.Clients[0]->IsHalted() || Game.Clients[2]->IsHalted());
	TestEqual(TEXT("Nothing refused or dropped"), Game.TotalRefused() + Game.Dropped, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
