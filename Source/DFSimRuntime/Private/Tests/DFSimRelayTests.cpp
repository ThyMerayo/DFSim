// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimRelay.h"
#include "DFSimSessionParams.h"
#include "Lockstep/DesyncDetector.h"
#include "Lockstep/InputMessage.h"
#include "Lockstep/MessageHeader.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_RELAY_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace DFSim::Tests
{
	struct FRecordingPort : IDFSimRelayPort
	{
		struct FDelivery
		{
			uint16 From = 0;
			TArray<uint8> Bytes;
		};

		virtual void Deliver(uint16 From, TConstArrayView<uint8> Message) override
		{
			FDelivery Delivery;
			Delivery.From = From;
			Delivery.Bytes = TArray<uint8>(Message.GetData(), Message.Num());
			Deliveries.Add(Delivery);
		}

		TArray<FDelivery> Deliveries;
	};

	TArray<uint8> InputFrom(uint16 Player, uint32 Tick)
	{
		FInputMessage Message;
		Message.Player = Player;
		Message.Tick = Tick;
		FCommand Command;
		Command.Type = 1;
		Command.Args[2] = 77;
		Message.Commands.Add(Command);
		FByteWriter Wire;
		FMessageHeader::Write(Wire, EMessageType::Input);
		(void)Message.Write(Wire);
		return Wire.Bytes;
	}

	TArray<uint8> ChecksumFrom(uint16 Player)
	{
		FChecksumMessage Message;
		Message.Player = Player;
		Message.TickCount = 30;
		Message.Hash = 0xabcdef;
		FByteWriter Wire;
		FMessageHeader::Write(Wire, EMessageType::Checksum);
		Message.Write(Wire);
		return Wire.Bytes;
	}
} // namespace DFSim::Tests

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimRelayTest, "DFSim.Runtime.Relay.Routing", DFSIM_RELAY_TEST_FLAGS)

bool FDFSimRelayTest::RunTest(const FString& Parameters)
{
	using namespace DFSim::Tests;

	FRecordingPort Ports[4];
	FDFSimRelay Relay(3);
	TestEqual(TEXT("First player"), Relay.Join(Ports[0]), 0);
	TestEqual(TEXT("Second player"), Relay.Join(Ports[1]), 1);
	TestFalse(TEXT("Not full yet"), Relay.IsFull());
	TestEqual(TEXT("Third player"), Relay.Join(Ports[2]), 2);
	TestTrue(TEXT("Full"), Relay.IsFull());
	TestEqual(TEXT("A fourth does not fit"), Relay.Join(Ports[3]), int32(INDEX_NONE));
	TestEqual(TEXT("Three joined"), Relay.NumJoined(), 3);

	// A message reaches everybody but its sender, byte for byte
	const TArray<uint8> Input = InputFrom(1, 12);
	TestEqual(TEXT("Input forwarded"), Relay.Forward(1, Input), ERelayResult::Forwarded);
	TestEqual(TEXT("Player 0 got it"), Ports[0].Deliveries.Num(), 1);
	TestEqual(TEXT("Player 2 got it"), Ports[2].Deliveries.Num(), 1);
	TestEqual(TEXT("The sender did not"), Ports[1].Deliveries.Num(), 0);
	TestEqual(TEXT("Marked as from player 1"), int32(Ports[0].Deliveries[0].From), 1);
	TestTrue(TEXT("Same bytes"), Ports[2].Deliveries[0].Bytes == Input);

	const TArray<uint8> Checksum = ChecksumFrom(0);
	TestEqual(TEXT("Checksum forwarded"), Relay.Forward(0, Checksum), ERelayResult::Forwarded);
	TestEqual(TEXT("Player 1 got it"), Ports[1].Deliveries.Num(), 1);
	TestEqual(TEXT("Player 2 got it too"), Ports[2].Deliveries.Num(), 2);

	// Nobody speaks for somebody else, and nothing odd gets through
	const int32 Before = Ports[0].Deliveries.Num() + Ports[1].Deliveries.Num() + Ports[2].Deliveries.Num();
	TestEqual(TEXT("Player 1 claiming to be 2"), Relay.Forward(1, InputFrom(2, 12)), ERelayResult::WrongSender);
	TestEqual(TEXT("A checksum claiming to be 0"), Relay.Forward(2, ChecksumFrom(0)), ERelayResult::WrongSender);
	TestEqual(TEXT("Nobody at that connection"), Relay.Forward(9, InputFrom(9, 12)), ERelayResult::UnknownSender);
	TestEqual(TEXT("Empty"), Relay.Forward(1, TConstArrayView<uint8>()), ERelayResult::Malformed);
	TArray<uint8> WrongVersion = Input;
	WrongVersion[0] = 99;
	TestEqual(TEXT("Wrong protocol version"), Relay.Forward(1, WrongVersion), ERelayResult::Malformed);
	TArray<uint8> HeaderOnly = Input;
	HeaderOnly.SetNum(DFSim::FMessageHeader::SerializedSize);
	TestEqual(TEXT("A header and no player"), Relay.Forward(1, HeaderOnly), ERelayResult::Malformed);
	TArray<uint8> Huge = Input;
	Huge.SetNumZeroed(FDFSimRelay::MaxMessageSize + 1);
	TestEqual(TEXT("Oversized"), Relay.Forward(1, Huge), ERelayResult::TooLarge);
	const int32 After = Ports[0].Deliveries.Num() + Ports[1].Deliveries.Num() + Ports[2].Deliveries.Num();
	TestEqual(TEXT("None of them was delivered"), After, Before);

	// A message of the largest legal size passes
	DFSim::FInputMessage Biggest;
	Biggest.Player = 1;
	Biggest.Commands.SetNum(DFSim::FInputMessage::MaxCommands);
	DFSim::FByteWriter Wire;
	DFSim::FMessageHeader::Write(Wire, DFSim::EMessageType::Input);
	TestTrue(TEXT("Written"), Biggest.Write(Wire));
	TestEqual(TEXT("A full input message is forwarded"), Relay.Forward(1, Wire.Bytes), ERelayResult::Forwarded);

	// A player who left is neither heard nor spoken to, and their seat is free for the next one
	Relay.Leave(2);
	const int32 ToTwo = Ports[2].Deliveries.Num();
	TestEqual(TEXT("Heard no more"), Relay.Forward(2, InputFrom(2, 13)), ERelayResult::UnknownSender);
	TestEqual(TEXT("Others still forwarded"), Relay.Forward(0, ChecksumFrom(0)), ERelayResult::Forwarded);
	TestEqual(TEXT("Nothing sent to the one who left"), Ports[2].Deliveries.Num(), ToTwo);
	TestFalse(TEXT("Their seat is free"), Relay.IsFull());
	TestFalse(TEXT("Empty"), Relay.IsOccupied(2));
	FRecordingPort Back;
	TestEqual(TEXT("The next to join takes it"), Relay.Join(Back), 2);
	TestEqual(TEXT("They are heard again"), Relay.Forward(2, InputFrom(2, 13)), ERelayResult::Forwarded);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimSessionParamsTest, "DFSim.Runtime.Relay.Params", DFSIM_RELAY_TEST_FLAGS)

bool FDFSimSessionParamsTest::RunTest(const FString& Parameters)
{
	FDFSimSessionParams Params;
	Params.PlayerCount = 4;
	Params.InputDelay = 6;
	Params.ChecksumInterval = 20;
	Params.TickRate = 25;
	Params.MaxCatchUp = 5;
	Params.SimVersion = 9;
	Params.Seed = -3;
	TestTrue(TEXT("Valid"), Params.IsValid());

	const DFSim::FLockstepConfig Config = Params.ToConfig(2);
	TestEqual(TEXT("Players"), int32(Config.PlayerCount), 4);
	TestEqual(TEXT("Local player"), int32(Config.LocalPlayer), 2);
	TestEqual(TEXT("Delay"), Config.InputDelay, 6u);
	TestEqual(TEXT("Interval"), Config.ChecksumInterval, 20u);
	TestEqual(TEXT("Rate"), Config.TickRate, 25u);
	TestEqual(TEXT("Catch up"), Config.MaxCatchUp, 5u);
	TestEqual(TEXT("Version"), Config.SimVersion, 9u);
	TestEqual(TEXT("The seed keeps its bits"), Config.Seed, uint64(-3));

	FDFSimSessionParams Bad = Params;
	Bad.PlayerCount = 0;
	TestFalse(TEXT("No players"), Bad.IsValid());
	Bad = Params;
	Bad.InputDelay = -1;
	TestFalse(TEXT("Negative delay"), Bad.IsValid());
	Bad = Params;
	Bad.ChecksumInterval = 0;
	TestFalse(TEXT("No interval"), Bad.IsValid());
	Bad = Params;
	Bad.TickRate = 0;
	TestFalse(TEXT("No rate"), Bad.IsValid());
	Bad = Params;
	Bad.PlayerCount = 70000;
	TestFalse(TEXT("More players than a player number holds"), Bad.IsValid());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
