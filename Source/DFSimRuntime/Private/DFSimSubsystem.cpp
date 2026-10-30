// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimSubsystem.h"

#include "DFSimTransport.h"

bool UDFSimSubsystem::StartSession(const DFSim::FLockstepConfig& Config, TUniquePtr<DFSim::ISimulation> InSimulation, TSharedRef<IDFSimTransport> InTransport)
{
	if (Client.IsValid() || !InSimulation.IsValid() || Config.PlayerCount == 0 || Config.LocalPlayer >= Config.PlayerCount || Config.TickRate == 0)
	{
		return false;
	}
	Simulation = MoveTemp(InSimulation);
	Transport = InTransport;
	Client = MakeUnique<DFSim::FLockstepClient>(Config, *Simulation);
	bDesyncBroadcast = false;
	return true;
}

bool UDFSimSubsystem::StartLateJoinedSession(
	const DFSim::FLockstepConfig& Config, TUniquePtr<DFSim::ISimulation> InSimulation, TSharedRef<IDFSimTransport> InTransport, const DFSim::FLateJoinBundle& Bundle)
{
	if (Client.IsValid() || !InSimulation.IsValid() || Config.PlayerCount == 0 || Config.LocalPlayer >= Config.PlayerCount || Config.TickRate == 0 || Bundle.Player != Config.LocalPlayer
		|| Bundle.Active.Num() != Config.PlayerCount || !Bundle.Snapshot.Restore(*InSimulation, Config.SimVersion))
	{
		return false;
	}
	Simulation = MoveTemp(InSimulation);
	Transport = InTransport;
	Client = MakeUnique<DFSim::FLockstepClient>(Config, *Simulation, DFSim::FLateJoin{ Bundle.Snapshot.Tick, Bundle.NextIssue });
	bDesyncBroadcast = false;
	if (!Bundle.Prime(*Client))
	{
		StopSession();
		return false;
	}
	return true;
}

void UDFSimSubsystem::SetPlayerActive(uint16 Player, bool bActive)
{
	if (Client.IsValid())
	{
		Client->SetPlayerActive(Player, bActive);
	}
}

void UDFSimSubsystem::StopSession()
{
	Client.Reset();
	Transport.Reset();
	Simulation.Reset();
}

bool UDFSimSubsystem::QueueCommand(const DFSim::FCommand& Command)
{
	return Client.IsValid() && Client->QueueCommand(Command);
}

DFSim::EReceiveResult UDFSimSubsystem::ReceiveMessage(uint16 From, TConstArrayView<uint8> Message)
{
	if (!Client.IsValid())
	{
		return DFSim::EReceiveResult::Rejected;
	}
	const DFSim::EReceiveResult Result = Client->Receive(From, Message.GetData(), Message.Num());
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
		OnDesync.Broadcast(Client->GetDesyncDetector().GetReport());
	}
}
