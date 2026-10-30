// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimSmoke.h"

#if !UE_BUILD_SHIPPING

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

#include "DFSimFactoryView.h"
#include "DFSimNetworkSubsystem.h"
#include "DFSimSubsystem.h"
#include "Factory/FactorySimulation.h"
#include "Testing/ToySimulation.h"

DEFINE_LOG_CATEGORY_STATIC(LogDFSimSmoke, Log, All);

namespace DFSimSmoke
{
	// With -DFSimLate the host starts alone and the client joins the game in progress, so the game runs longer
	constexpr uint32 TicksToRun = 300;
	constexpr uint32 TicksToRunLate = 1500;
	// The checkpoint whose hash both peers print, long after it was verified
	constexpr int32 CheckedChecksum = 8;
	constexpr double LingerSeconds = 3.0;

	bool IsLate()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("DFSimLate"));
	}

	// With -DFSimFactory the game is the factory simulation instead of the toy one: both players keep building the same
	// line of miner, belt, furnace, belt and chest, whoever's command comes first in the agreed order winning
	bool IsFactory()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("DFSimFactory"));
	}

	constexpr uint64 GameSeed = 12345;
	constexpr int32 LineLength = 5;

	// Where the line goes: the first ore tile with room for it to the east, found in a world of the game's seed
	bool FindLineStart(int32& OutX, int32& OutY)
	{
		const DFSim::FFactorySimulation World(GameSeed);
		for (int32 Y = 0; Y < DFSim::FFactorySimulation::Height; ++Y)
		{
			for (int32 X = 0; X + LineLength <= DFSim::FFactorySimulation::Width; ++X)
			{
				if (World.GetTile(X, Y).Ore != 0)
				{
					OutX = X;
					OutY = Y;
					return true;
				}
			}
		}
		return false;
	}

	// The Step-th building of the line, east-facing
	DFSim::FCommand LineCommand(int32 Step)
	{
		static constexpr DFSim::EBuilding Line[LineLength] = { DFSim::EBuilding::Miner, DFSim::EBuilding::Belt, DFSim::EBuilding::Furnace, DFSim::EBuilding::Belt, DFSim::EBuilding::Chest };
		int32 X = 0;
		int32 Y = 0;
		(void)FindLineStart(X, Y);
		DFSim::FCommand Command;
		Command.Type = static_cast<uint16>(DFSim::EFactoryCommand::Place);
		Command.Args[0] = X + Step;
		Command.Args[1] = Y;
		Command.Args[2] = static_cast<int32>(Line[Step]);
		Command.Args[3] = static_cast<int32>(DFSim::EDirection::East);
		return Command;
	}

	FDelegateHandle InitHandle;
	FTSTicker::FDelegateHandle TickHandle;
	int32 Frame = 0;
	double FinishedAt = -1.0;
	bool bReported = false;
	bool bViewSpawned = false;
	bool bShotTaken = false;

	FDFSimSessionParams MakeParams()
	{
		FDFSimSessionParams Params;
		Params.PlayerCount = 2;
		Params.MinPlayers = IsLate() ? 1 : 0;
		Params.InputDelay = 4;
		Params.ChecksumInterval = 30;
		Params.TickRate = 30;
		Params.SimVersion = IsFactory() ? DFSim::FFactorySimulation::Version : DFSim::FToySim::Version;
		Params.Seed = GameSeed;
		return Params;
	}

	void OnWorldInitialized(UWorld* World, const UWorld::InitializationValues)
	{
		if (World == nullptr || !World->IsGameWorld())
		{
			return;
		}
		if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(World))
		{
			Network->SetSimulationFactory([](const FDFSimSessionParams& Params) -> TUniquePtr<DFSim::ISimulation> {
				if (IsFactory())
				{
					return MakeUnique<DFSim::FFactorySimulation>(static_cast<uint64>(Params.Seed));
				}
				return MakeUnique<DFSim::FToySimulation>(static_cast<uint64>(Params.Seed));
			});
		}
		World->OnWorldBeginPlay.AddLambda([WeakWorld = TWeakObjectPtr<UWorld>(World)]() {
			UWorld* Started = WeakWorld.Get();
			if (Started != nullptr && Started->GetNetMode() == NM_ListenServer)
			{
				UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(Started);
				UE_LOG(LogDFSimSmoke, Display, TEXT("Hosting: %s"), Network != nullptr && Network->HostSession(MakeParams()) ? TEXT("waiting for players") : TEXT("FAILED"));
			}
		});
	}

	UDFSimSubsystem* FindRunningSession()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(Context.World()); Sim != nullptr && Sim->IsSessionRunning())
			{
				return Sim;
			}
		}
		return nullptr;
	}

	bool OnTick(float DeltaTime)
	{
		UDFSimSubsystem* Sim = FindRunningSession();
		if (Sim == nullptr || bReported)
		{
			return true;
		}

		// Both peers issue a command every few frames
		if (++Frame % 15 == 0)
		{
			DFSim::FCommand Command;
			if (IsFactory())
			{
				// A building every half second, in the order of the line, then nothing more
				const int32 Step = Frame / 15 - 1;
				if (Step < LineLength)
				{
					(void)Sim->QueueCommand(LineCommand(Step));
				}
			}
			else
			{
				Command.Type = 0;
				Command.Args[0] = Frame;
				Command.Args[1] = 1 << 16;
				(void)Sim->QueueCommand(Command);
			}
		}

		const DFSim::FLockstepClient& Client = *Sim->GetClient();

		// With -DFSimView (needs rendering, so not for the scripted runs) the factory is drawn, and -DFSimShot=<file.png>
		// saves a screenshot of it once a few hundred ticks have run
		if (IsFactory() && !bViewSpawned && FParse::Param(FCommandLine::Get(), TEXT("DFSimView")))
		{
			bViewSpawned = Sim->GetWorld()->SpawnActor<ADFSimFactoryView>() != nullptr;
		}
		FString ShotPath;
		if (bViewSpawned && !bShotTaken && FParse::Value(FCommandLine::Get(), TEXT("DFSimShot="), ShotPath) && Client.GetTick() >= 250)
		{
			FScreenshotRequest::RequestScreenshot(ShotPath, false, false);
			bShotTaken = true;
		}
		if (Client.GetTick() >= (IsLate() ? TicksToRunLate : TicksToRun) && FinishedAt < 0.0)
		{
			FinishedAt = FPlatformTime::Seconds();
		}
		// Linger, so the other peer can finish too before this one stops answering
		if (Client.IsHalted() || (FinishedAt >= 0.0 && FPlatformTime::Seconds() - FinishedAt > LingerSeconds))
		{
			const DFSim::FReplay& Replay = Client.GetReplay();
			const uint64 Checked = Replay.Checksums.IsValidIndex(CheckedChecksum) ? Replay.Checksums[CheckedChecksum] : 0;
			int32 Commands = 0;
			for (const DFSim::FCommand& Command : Replay.Commands)
			{
				Commands += Command.Tick < static_cast<uint32>((CheckedChecksum + 1) * Client.GetConfig().ChecksumInterval) ? 1 : 0;
			}
			if (const DFSim::FFactorySimulation* Factory = IsFactory() ? static_cast<const DFSim::FFactorySimulation*>(Sim->GetSimulation()) : nullptr)
			{
				UE_LOG(LogDFSimSmoke, Display, TEXT("FACTORY buildings=%d mined=%u delivered=%u smelted=%u refused=%u"), Factory->CountBuildings(), Factory->GetMined(), Factory->GetDelivered(),
					Factory->GetSmelted(), Factory->GetRefused());
			}
			UE_LOG(LogDFSimSmoke, Display, TEXT("RESULT player=%d tick=%u halted=%d verified=%u checksum=%016llx commands=%d"), Client.GetConfig().LocalPlayer, Client.GetTick(),
				Client.IsHalted() ? 1 : 0, Client.GetDesyncDetector().VerifiedTick(), Checked, Commands);
			bReported = true;
			FPlatformMisc::RequestExit(false);
		}
		return true;
	}

	void Register()
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("DFSimSmoke")))
		{
			return;
		}
		InitHandle = FWorldDelegates::OnPostWorldInitialization.AddStatic(&OnWorldInitialized);
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&OnTick), 0.0f);
	}

	void Unregister()
	{
		FWorldDelegates::OnPostWorldInitialization.Remove(InitHandle);
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	}
} // namespace DFSimSmoke

#else

namespace DFSimSmoke
{
	void Register() {}
	void Unregister() {}
} // namespace DFSimSmoke

#endif
