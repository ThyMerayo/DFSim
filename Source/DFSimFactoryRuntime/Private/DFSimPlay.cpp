// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimPlay.h"

#if !UE_BUILD_SHIPPING

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Math/RandomStream.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

// clang-format off
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <processthreadsapi.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif
// clang-format on

#include "DFSimContentSession.h"
#include "DFSimFactoryBot.h"
#include "DFSimFactoryView.h"
#include "DFSimHostScreen.h"
#include "DFSimLog.h"
#include "DFSimNetworkSubsystem.h"
#include "DFSimSubsystem.h"
#include "Factory/FactorySimulation.h"

namespace DFSimPlay
{
	// A bot issues a command every this many frames
	constexpr int32 BotInterval = 20;

	FDelegateHandle InitHandle;
	FTSTicker::FDelegateHandle TickHandle;
	TWeakObjectPtr<ADFSimFactoryView> View;
	FRandomStream Random;
	bool bSeeded = false;
	int32 Frame = 0;
	double StartedAt = -1.0;
	bool bReported = false;
	bool bShotTaken = false;

	int32 IntParam(const TCHAR* Name, int32 Default)
	{
		int32 Value = Default;
		FParse::Value(FCommandLine::Get(), Name, Value);
		return Value;
	}

	FDFSimSessionParams MakeParams()
	{
		FDFSimSessionParams Params;
		Params.PlayerCount = FMath::Clamp(IntParam(TEXT("DFSimPlayers="), 4), 1, 16);
		Params.MinPlayers = FMath::Clamp(IntParam(TEXT("DFSimMinPlayers="), 1), 1, Params.PlayerCount);
		Params.InputDelay = 4;
		Params.ChecksumInterval = 30;
		Params.TickRate = 30;
		Params.SimVersion = DFSim::FFactorySimulation::Version;
		Params.Seed = IntParam(TEXT("DFSimSeed="), 2024);
		// -DFSimMods=<pack ids> on the host: the game uses those mods, and the others learn of them from the host's parameters
		FString Mods;
		if (FParse::Value(FCommandLine::Get(), TEXT("DFSimMods="), Mods))
		{
			TArray<uint64> PackIds;
			FString Error;
			if (!DFSimContent::ParsePackIds(Mods, PackIds, Error) || !DFSimContent::SetUpSession(Params, PackIds, Error))
			{
				UE_LOG(LogDFSimNet, Error, TEXT("Play: the mods cannot be used: %s"), *Error);
				Params.PlayerCount = 0;
			}
		}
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
			DFSimContent::SetUpNetwork(*Network);
		}
		World->OnWorldBeginPlay.AddLambda([WeakWorld = TWeakObjectPtr<UWorld>(World)]() {
			UWorld* Started = WeakWorld.Get();
			if (Started != nullptr && Started->GetNetMode() == NM_ListenServer)
			{
				UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(Started);
				if (FParse::Param(FCommandLine::Get(), TEXT("DFSimHostScreen")))
				{
					// The host chooses on a screen, and the game is hosted when it presses Host
					const bool bShown = Network != nullptr && DFSimHostScreen::Show(*Started, MakeParams(), DFSimHostScreen::FOnHost::CreateLambda([Network](const FDFSimSessionParams& Params) {
						if (!Network->HostSession(Params))
						{
							UE_LOG(LogDFSimNet, Error, TEXT("Play: could not host the game"));
						}
					}));
					if (!bShown)
					{
						UE_LOG(LogDFSimNet, Error, TEXT("Play: could not show the host screen"));
					}
				}
				else if (Network == nullptr || !Network->HostSession(MakeParams()))
				{
					UE_LOG(LogDFSimNet, Error, TEXT("Play: could not host the game"));
				}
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

	// What the peer ended with, one line for a script to read
	void Report(const UDFSimSubsystem& Sim)
	{
		const DFSim::FLockstepClient& Client = *Sim.GetClient();
		const DFSim::FFactorySimulation& Factory = static_cast<const DFSim::FFactorySimulation&>(*Sim.GetSimulation());
		int32 Owned[DFSimView::MaxOwners] = {};
		for (int32 Index = 0; Index < DFSim::FFactorySimulation::TileCount; ++Index)
		{
			const DFSim::FTile& Tile = Factory.GetTile(Index % DFSim::FFactorySimulation::Width, Index / DFSim::FFactorySimulation::Width);
			if (Tile.Building != static_cast<DFSim::KindIndex>(DFSim::EBuilding::None))
			{
				++Owned[Tile.Owner % DFSimView::MaxOwners];
			}
		}
		FString Owners;
		for (int32 Player = 0; Player < DFSimView::MaxOwners; ++Player)
		{
			Owners += FString::Printf(TEXT("%s%d"), Player == 0 ? TEXT("") : TEXT(","), Owned[Player]);
		}
		UE_LOG(LogDFSim, Display, TEXT("PLAY player=%d of %d tick=%u verified=%u halted=%d buildings=%d placed=%u refused=%u mined=%u delivered=%u produced=%u owners=%s"),
			Client.GetConfig().LocalPlayer, Client.GetConfig().PlayerCount, Client.GetTick(), Client.GetDesyncDetector().VerifiedTick(), Client.IsHalted() ? 1 : 0, Factory.CountBuildings(),
			Factory.GetPlaced(), Factory.GetRefused(), Factory.GetMined(), Factory.GetDelivered(), Factory.GetProduced(), *Owners);
	}

	// While the host screen is up there is no game to report on: with -DFSimPlayExit and -DFSimPlayShot the screen is photographed after three seconds and
	// the process ends after five
	void ScriptHostScreen()
	{
		static double ShownAt = -1.0;
		FString ShotPath;
		if (IntParam(TEXT("DFSimPlayExit="), 0) <= 0)
		{
			return;
		}
		if (ShownAt < 0.0)
		{
			ShownAt = FPlatformTime::Seconds();
		}
		if (!bShotTaken && FParse::Value(FCommandLine::Get(), TEXT("DFSimPlayShot="), ShotPath) && FPlatformTime::Seconds() - ShownAt > 3.0)
		{
			FScreenshotRequest::RequestScreenshot(ShotPath, true, false);
			bShotTaken = true;
		}
		if (FPlatformTime::Seconds() - ShownAt > 5.0)
		{
			FPlatformMisc::RequestExit(false);
		}
	}

	bool OnTick(float DeltaTime)
	{
		UDFSimSubsystem* Sim = FindRunningSession();
		if (Sim == nullptr && DFSimHostScreen::IsShown())
		{
			ScriptHostScreen();
		}
		if (Sim == nullptr || bReported)
		{
			return true;
		}
		if (StartedAt < 0.0)
		{
			StartedAt = FPlatformTime::Seconds();
		}

		// One view per game world: a client's world is replaced when it travels to the host
		if (!View.IsValid() || View->GetWorld() != Sim->GetWorld())
		{
			View = Sim->GetWorld()->SpawnActor<ADFSimFactoryView>();
		}

		const DFSim::FLockstepClient& Client = *Sim->GetClient();
		if (FParse::Param(FCommandLine::Get(), TEXT("DFSimBot")) && !Client.IsHalted() && ++Frame % BotInterval == 0)
		{
			if (!bSeeded)
			{
				// Its own stream, a different one for each player, so the peers do not all choose alike
				Random.Initialize(1000 + Client.GetConfig().LocalPlayer * 7919);
				bSeeded = true;
			}
			(void)Sim->QueueCommand(DFSimView::BotCommand(static_cast<const DFSim::FFactorySimulation&>(*Sim->GetSimulation()), Random));
		}

		const int32 ExitAfter = IntParam(TEXT("DFSimPlayExit="), 0);
		// -DFSimPlayShot=<file.png> saves a screenshot, with the status line, a few seconds before the exit
		FString ShotPath;
		if (ExitAfter > 0 && !bShotTaken && FParse::Value(FCommandLine::Get(), TEXT("DFSimPlayShot="), ShotPath) && FPlatformTime::Seconds() - StartedAt > ExitAfter - 3)
		{
			FScreenshotRequest::RequestScreenshot(ShotPath, true, false);
			bShotTaken = true;
		}
		if (ExitAfter > 0 && FPlatformTime::Seconds() - StartedAt > ExitAfter)
		{
			Report(*Sim);
			bReported = true;
			FPlatformMisc::RequestExit(false);
		}
		return true;
	}

	// With -DFSimNoThrottle a window that is not the one in front keeps running at full speed: several windows of a playtest share a machine, and a lockstep game
	// goes at the pace of its slowest peer, so a window that is slowed down for being in the background slows the others down too
	void ApplyNoThrottle()
	{
		if (IConsoleVariable* Idle = IConsoleManager::Get().FindConsoleVariable(TEXT("t.IdleWhenNotForeground")))
		{
			Idle->Set(0, ECVF_SetByCommandline);
		}
#if PLATFORM_WINDOWS
		// Windows slows a process that is in the background (power throttling, and a timer that ignores the resolution it asked for): this process opts out of both
		PROCESS_POWER_THROTTLING_STATE State = {};
		State.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
		State.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
		State.StateMask = 0;
		const bool bThrottling = SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &State, sizeof(State)) != 0;
		const bool bPriority = SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS) != 0;
		UE_LOG(LogDFSim, Display, TEXT("Play: no throttling in the background (power throttling %s, priority %s)"), bThrottling ? TEXT("off") : TEXT("could not be turned off"),
			bPriority ? TEXT("above normal") : TEXT("unchanged"));
#else
		UE_LOG(LogDFSim, Display, TEXT("Play: no throttling in the background (only the engine's own idling is turned off on this platform)"));
#endif
	}

	void Register()
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("DFSimPlay")))
		{
			return;
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("DFSimNoThrottle")))
		{
			ApplyNoThrottle();
		}
		InitHandle = FWorldDelegates::OnPostWorldInitialization.AddStatic(&OnWorldInitialized);
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&OnTick), 0.0f);
	}

	void Unregister()
	{
		FWorldDelegates::OnPostWorldInitialization.Remove(InitHandle);
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	}
} // namespace DFSimPlay

#else

namespace DFSimPlay
{
	void Register() {}
	void Unregister() {}
} // namespace DFSimPlay

#endif
