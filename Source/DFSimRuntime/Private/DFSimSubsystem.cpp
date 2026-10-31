// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimSubsystem.h"

#include "DFSimLog.h"
#include "DFSimTransport.h"

namespace
{
	const TCHAR* ResultName(DFSim::EReceiveResult Result)
	{
		switch (Result)
		{
			case DFSim::EReceiveResult::Accepted:
				return TEXT("accepted");
			case DFSim::EReceiveResult::Stale:
				return TEXT("stale");
			case DFSim::EReceiveResult::Malformed:
				return TEXT("malformed");
			case DFSim::EReceiveResult::WrongSender:
				return TEXT("wrong sender");
			case DFSim::EReceiveResult::Conflict:
				return TEXT("conflicting");
			default:
				return TEXT("rejected");
		}
	}
} // namespace

bool UDFSimSubsystem::StartSession(const DFSim::FLockstepConfig& Config, TUniquePtr<DFSim::ISimulation> InSimulation, TSharedRef<IDFSimTransport> InTransport)
{
	if (Client.IsValid() || !InSimulation.IsValid() || Config.PlayerCount == 0 || Config.LocalPlayer >= Config.PlayerCount || Config.TickRate == 0)
	{
		UE_LOG(LogDFSim, Warning, TEXT("Could not start a session: %s"), Client.IsValid() ? TEXT("one is running already") : TEXT("no simulation, or a bad config"));
		return false;
	}
	Simulation = MoveTemp(InSimulation);
	Transport = InTransport;
	Client = MakeUnique<DFSim::FLockstepClient>(Config, *Simulation);
	bDesyncBroadcast = false;
	LoggedVerified = 0;
	UE_LOG(LogDFSim, Log, TEXT("Session started: player %d of %d, %u ticks a second, input delay %u, checksum every %u ticks, simulation version %u, seed %llu"), Config.LocalPlayer,
		Config.PlayerCount, Config.TickRate, Config.InputDelay, Config.ChecksumInterval, Config.SimVersion, Config.Seed);
	return true;
}

bool UDFSimSubsystem::StartLateJoinedSession(
	const DFSim::FLockstepConfig& Config, TUniquePtr<DFSim::ISimulation> InSimulation, TSharedRef<IDFSimTransport> InTransport, const DFSim::FLateJoinBundle& Bundle)
{
	if (Client.IsValid() || !InSimulation.IsValid() || Config.PlayerCount == 0 || Config.LocalPlayer >= Config.PlayerCount || Config.TickRate == 0 || Bundle.Player != Config.LocalPlayer
		|| Bundle.Active.Num() != Config.PlayerCount)
	{
		UE_LOG(LogDFSim, Warning, TEXT("Could not join a game in progress: %s"), Client.IsValid() ? TEXT("a session is running already") : TEXT("no simulation, or the bundle does not fit the config"));
		return false;
	}
	UE_LOG(LogDFSim, Verbose, TEXT("Restoring the snapshot of tick %u (hash %016llx) into a new simulation"), Bundle.Snapshot.Tick, Bundle.Snapshot.Hash);
	if (!Bundle.Snapshot.Restore(*InSimulation, Config.SimVersion))
	{
		UE_LOG(LogDFSim, Warning, TEXT("Could not join a game in progress: the snapshot of tick %u does not restore, or restores to another state (simulation version %u here, %u in the snapshot)"),
			Bundle.Snapshot.Tick, Config.SimVersion, Bundle.Snapshot.SimVersion);
		return false;
	}
	Simulation = MoveTemp(InSimulation);
	Transport = InTransport;
	Client = MakeUnique<DFSim::FLockstepClient>(Config, *Simulation, DFSim::FLateJoin{ Bundle.Snapshot.Tick, Bundle.NextIssue });
	bDesyncBroadcast = false;
	LoggedVerified = 0;
	if (!Bundle.Prime(*Client))
	{
		UE_LOG(LogDFSim, Warning, TEXT("Could not join a game in progress: one of the %d messages sent with the snapshot was refused"), Bundle.Messages.Num());
		StopSession();
		return false;
	}
	UE_LOG(LogDFSim, Log, TEXT("Session joined in progress: player %d of %d at tick %u (snapshot hash %016llx), caught up with %d messages, issuing from tick %u"), Config.LocalPlayer,
		Config.PlayerCount, Bundle.Snapshot.Tick, Bundle.Snapshot.Hash, Bundle.Messages.Num(), Bundle.NextIssue);
	return true;
}

void UDFSimSubsystem::SetPlayerActive(uint16 Player, bool bActive, uint32 FromTick)
{
	if (Client.IsValid())
	{
		Client->SetPlayerActive(Player, bActive, FromTick);
		UE_LOG(LogDFSim, Log, TEXT("Seat %d is %s from now on, at tick %u%s"), Player, bActive ? TEXT("played") : TEXT("empty, not waited for"), Client->GetTick(),
			bActive ? *FString::Printf(TEXT(" (their first hash is for the checkpoint after tick %u)"), FromTick) : TEXT(""));
	}
}

void UDFSimSubsystem::StopSession()
{
	if (Client.IsValid())
	{
		UE_LOG(LogDFSim, Log, TEXT("Session stopped at tick %u, agreed with the other peers through tick %u%s"), Client->GetTick(), Client->GetDesyncDetector().VerifiedTick(),
			Client->IsHalted() ? TEXT(" (halted by a desync)") : TEXT(""));
	}
	Client.Reset();
	Transport.Reset();
	Simulation.Reset();
}

bool UDFSimSubsystem::QueueCommand(const DFSim::FCommand& Command)
{
	const bool bQueued = Client.IsValid() && Client->QueueCommand(Command);
	UE_LOG(LogDFSim, Verbose, TEXT("%s command type %u (%d, %d, %d, %d)%s"), bQueued ? TEXT("Queued") : TEXT("Could not queue"), Command.Type, Command.Args[0], Command.Args[1], Command.Args[2],
		Command.Args[3], Client.IsValid() ? *FString::Printf(TEXT(" at tick %u"), Client->GetTick()) : TEXT(": no session"));
	return bQueued;
}

DFSim::EReceiveResult UDFSimSubsystem::ReceiveMessage(uint16 From, TConstArrayView<uint8> Message)
{
	if (!Client.IsValid())
	{
		return DFSim::EReceiveResult::Rejected;
	}
	const DFSim::EReceiveResult Result = Client->Receive(From, Message.GetData(), Message.Num());
	if (Result == DFSim::EReceiveResult::Accepted || Result == DFSim::EReceiveResult::Stale)
	{
		UE_LOG(LogDFSim, VeryVerbose, TEXT("Message of %d bytes from player %d %s"), Message.Num(), From, ResultName(Result));
	}
	else
	{
		// A stale message is a harmless resend; the others are a peer or a connection misbehaving
		UE_LOG(LogDFSim, Warning, TEXT("Message of %d bytes from player %d %s"), Message.Num(), From, ResultName(Result));
	}
	BroadcastDesyncOnce();
	return Result;
}

void UDFSimSubsystem::AdvanceSession(double DeltaSeconds)
{
	if (!Client.IsValid())
	{
		return;
	}
	const uint64 ElapsedMicros = static_cast<uint64>(FMath::RoundToInt64(FMath::Max(0.0, DeltaSeconds) * 1.0e6));

	TArray<TArray<uint8>> Outgoing;
	(void)Client->Advance(ElapsedMicros, Outgoing);
	for (const TArray<uint8>& Message : Outgoing)
	{
		Transport->SendToOthers(Message);
	}
	if (!Outgoing.IsEmpty())
	{
		UE_LOG(LogDFSim, VeryVerbose, TEXT("Tick %u: sent %d messages"), Client->GetTick(), Outgoing.Num());
	}
	// Every checkpoint the peers agree on
	const uint32 Verified = Client->GetDesyncDetector().VerifiedTick();
	if (Verified != LoggedVerified)
	{
		LoggedVerified = Verified;
		UE_LOG(LogDFSim, VeryVerbose, TEXT("Tick %u: all peers agree through tick %u"), Client->GetTick(), Verified);
	}
	BroadcastDesyncOnce();
}

void UDFSimSubsystem::Tick(float DeltaTime)
{
	AdvanceSession(DeltaTime);
}

TStatId UDFSimSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDFSimSubsystem, STATGROUP_Tickables);
}

bool UDFSimSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDFSimSubsystem::Deinitialize()
{
	StopSession();
	Super::Deinitialize();
}

void UDFSimSubsystem::BroadcastDesyncOnce()
{
	if (!bDesyncBroadcast && Client.IsValid() && Client->IsHalted())
	{
		bDesyncBroadcast = true;
		const DFSim::FDesyncReport& Report = Client->GetDesyncDetector().GetReport();
		FString Hashes;
		for (int32 Player = 0; Player < Report.Hashes.Num(); ++Player)
		{
			Hashes += FString::Printf(TEXT(" player %d: %s"), Player, Report.Present.IsValidIndex(Player) && Report.Present[Player] != 0 ? *FString::Printf(TEXT("%016llx"), Report.Hashes[Player]) : TEXT("not in"));
		}
		FString Suspects;
		for (const uint16 Suspect : Report.Suspects)
		{
			Suspects += FString::Printf(TEXT(" %d"), Suspect);
		}
		UE_LOG(LogDFSim, Error, TEXT("Desync: the peers disagree on the state after %u ticks and agreed after %u, so the divergence is in between. Hashes:%s. Suspects:%s. The game is halted"),
			Report.TickCount, Report.LastVerifiedTick, *Hashes, Suspects.IsEmpty() ? TEXT(" none known") : *Suspects);
		OnDesync.Broadcast(Report);
	}
}
