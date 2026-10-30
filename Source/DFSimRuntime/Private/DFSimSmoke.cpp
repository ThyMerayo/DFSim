// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimSmoke.h"

#if !UE_BUILD_SHIPPING

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "DFSimNetworkSubsystem.h"
#include "DFSimSubsystem.h"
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

	FDelegateHandle InitHandle;
	FTSTicker::FDelegateHandle TickHandle;
	int32 Frame = 0;
	double FinishedAt = -1.0;
	bool bReported = false;

	FDFSimSessionParams MakeParams()
	{
		FDFSimSessionParams Params;
		Params.PlayerCount = 2;
		Params.MinPlayers = IsLate() ? 1 : 0;
		Params.InputDelay = 4;
		Params.ChecksumInterval = 30;
		Params.TickRate = 30;
		Params.SimVersion = DFSim::FToySim::Version;
		Params.Seed = 12345;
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
			Network->SetSimulationFactory([](const FDFSimSessionParams& Params) { return MakeUnique<DFSim::FToySimulation>(static_cast<uint64>(Params.Seed)); });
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
			Command.Type = 0;
			Command.Args[0] = Frame;
			Command.Args[1] = 1 << 16;
			(void)Sim->QueueCommand(Command);
		}

		const DFSim::FLockstepClient& Client = *Sim->GetClient();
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
