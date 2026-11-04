// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#include "DFSimLoopbackNetwork.h"
#include "DFSimSubsystem.h"
#include "Factory/FactorySimulation.h"

#if WITH_DEV_AUTOMATION_TESTS

#define DFSIM_FACTORY_GAME_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimFactoryGameTest, "DFSim.Runtime.Factory.Game", DFSIM_FACTORY_GAME_TEST_FLAGS)

bool FDFSimFactoryGameTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	constexpr int32 Players = 3;
	constexpr uint64 Seed = 5;
	constexpr int32 LineLength = 5;
	constexpr int32 Frames = 700;

	// Where the line goes: the first ore tile with room for it to the east
	int32 LineX = -1;
	int32 LineY = -1;
	{
		const FFactorySimulation World(Seed);
		for (int32 Y = 0; Y < FFactorySimulation::Height && LineX < 0; ++Y)
		{
			for (int32 X = 0; X + LineLength <= FFactorySimulation::Width; ++X)
			{
				if (World.GetTile(X, Y).Ore != 0)
				{
					LineX = X;
					LineY = Y;
					break;
				}
			}
		}
	}
	if (!TestTrue(TEXT("Found a place for the line"), LineX >= 0))
	{
		return false;
	}
	const EBuilding Line[LineLength] = { EBuilding::Miner, EBuilding::Belt, EBuilding::Furnace, EBuilding::Belt, EBuilding::Chest };
	auto Build = [&](int32 Step) {
		FCommand Command;
		Command.Type = static_cast<uint16>(EFactoryCommand::Place);
		Command.Args[0] = LineX + Step;
		Command.Args[1] = LineY;
		Command.Args[2] = static_cast<int32>(Line[Step]);
		Command.Args[3] = static_cast<int32>(EDirection::East);
		return Command;
	};

	const TSharedRef<FDFSimLoopbackNetwork> Network = MakeShared<FDFSimLoopbackNetwork>();
	TArray<TStrongObjectPtr<UDFSimSubsystem>> Peers;
	for (int32 Index = 0; Index < Players; ++Index)
	{
		Peers.Add(TStrongObjectPtr<UDFSimSubsystem>(NewObject<UDFSimSubsystem>(GetTransientPackage())));
		FLockstepConfig Config;
		Config.PlayerCount = Players;
		Config.LocalPlayer = static_cast<uint16>(Index);
		Config.InputDelay = 3;
		Config.ChecksumInterval = 10;
		Config.TickRate = 60;
		Config.SimVersion = FFactorySimulation::Version;
		Config.Seed = Seed;
		if (!TestTrue(TEXT("Started"), Peers[Index]->StartSession(Config, MakeUnique<FFactorySimulation>(Seed), Network->AddPeer(Config.LocalPlayer, *Peers[Index]))))
		{
			return false;
		}
	}

	int32 Refused = 0;
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		// The players build the line in turns, one building every ten frames
		if (Frame % 10 == 0 && Frame / 10 < LineLength)
		{
			TestTrue(TEXT("Queued"), Peers[(Frame / 10) % Players]->QueueCommand(Build(Frame / 10)));
		}
		// Player 2 also tries to build the miner's tile again, which every peer refuses alike
		if (Frame == 100)
		{
			TestTrue(TEXT("Queued the duplicate"), Peers[2]->QueueCommand(Build(0)));
		}
		for (const TStrongObjectPtr<UDFSimSubsystem>& Peer : Peers)
		{
			Peer->AdvanceSession(1.0 / 60.0);
		}
		Refused += Network->Deliver();
	}
	TestEqual(TEXT("Nothing was refused by the network"), Refused, 0);

	const FLockstepClient& First = *Peers[0]->GetClient();
	TestTrue(TEXT("The game ran"), First.GetTick() > 600);
	const FFactorySimulation& FirstWorld = static_cast<const FFactorySimulation&>(*Peers[0]->GetSimulation());
	for (const TStrongObjectPtr<UDFSimSubsystem>& Peer : Peers)
	{
		const FLockstepClient& Client = *Peer->GetClient();
		TestFalse(TEXT("Not halted"), Client.IsHalted());
		TestTrue(TEXT("Hashes were exchanged and verified"), Client.GetDesyncDetector().VerifiedTick() > 500);
		const int32 Checks = FMath::Min(Client.GetReplay().Checksums.Num(), First.GetReplay().Checksums.Num());
		for (int32 Index = 0; Index < Checks; ++Index)
		{
			TestEqual(TEXT("Same checksum"), Client.GetReplay().Checksums[Index], First.GetReplay().Checksums[Index]);
		}

		const FFactorySimulation& World = static_cast<const FFactorySimulation&>(*Peer->GetSimulation());
		TestEqual(TEXT("Five buildings"), World.CountBuildings(), LineLength);
		TestEqual(TEXT("The duplicate was refused"), World.GetRefused(), 1u);
		TestEqual(TEXT("Everyone built the same"), World.GetPlaced(), FirstWorld.GetPlaced());
		TestTrue(TEXT("Ore was mined"), World.GetMined() > 0);
		TestTrue(TEXT("Plates were made"), World.GetProduced() > 0);
		TestTrue(TEXT("And stored"), World.GetDelivered() > 0);
		// Each building is owned by the player whose command built it: the lockstep layer stamps who sent it
		for (int32 Step = 0; Step < LineLength; ++Step)
		{
			const FTile& Tile = World.GetTile(LineX + Step, LineY);
			TestEqual(TEXT("Built"), int32(Tile.Building), static_cast<int32>(Line[Step]));
			TestEqual(TEXT("By the player who asked"), int32(Tile.Owner), Step % Players);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
