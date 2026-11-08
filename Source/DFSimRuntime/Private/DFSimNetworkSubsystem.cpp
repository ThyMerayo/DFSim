// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimNetworkSubsystem.h"

#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"

#include "DFSimLateJoin.h"
#include "DFSimLink.h"
#include "DFSimLog.h"
#include "DFSimPlayerId.h"
#include "DFSimSubsystem.h"
#include "DFSimTransport.h"
#include "Snapshot/LateJoinBundle.h"

// The relay's way to a remote peer: its link. While the peer is being sent its join bundle everything else for it waits
// in order, because the bundle must be complete before the first message that continues from it.
class UDFSimNetworkSubsystem::FRemotePort : public IDFSimRelayPort
{
public:
	FRemotePort(ADFSimLink& InLink, AController& InController) : Link(&InLink), Controller(&InController) {}

	virtual void Deliver(uint16 From, TConstArrayView<uint8> Message) override
	{
		FHeld Held;
		Held.From = From;
		Held.Bytes = TArray<uint8>(Message.GetData(), Message.Num());
		Send(Held);
	}

	void SetSeatActive(uint16 Seat, bool bActive, uint32 FromTick)
	{
		FHeld Held;
		Held.bControl = true;
		Held.From = Seat;
		Held.bActive = bActive;
		Held.FromTick = FromTick;
		Send(Held);
	}

	// Sends some of the chunks of the bundle and, with the last, everything that waited
	void Pump(int32 MaxChunks)
	{
		ADFSimLink* Target = Link.Get();
		for (int32 Count = 0; bTransferring && Count < MaxChunks; ++Count)
		{
			if (Target != nullptr)
			{
				Target->ClientLateJoinChunk(Offset, Chunks[NextChunk]);
			}
			UE_LOG(
				LogDFSimNet, Verbose, TEXT("Sent piece %d of %d (%d bytes at offset %d) of the game in progress to player %d"), NextChunk + 1, Chunks.Num(), Chunks[NextChunk].Num(), Offset, Player);
			Offset += Chunks[NextChunk].Num();
			if (++NextChunk >= Chunks.Num())
			{
				UE_LOG(LogDFSimNet, Log, TEXT("The game in progress is sent to player %d (%d bytes); %d messages that waited go out now"), Player, Offset, Waiting.Num());
				bTransferring = false;
				Chunks.Reset();
				for (const FHeld& Held : Waiting)
				{
					Dispatch(Held);
				}
				Waiting.Reset();
			}
		}
	}

	// Chunks of content the peer asked for, sent a few a frame whatever else is going on: they are not part of the bundle, and nothing waits for them here
	struct FContentChunk
	{
		int64 ContentId = 0;
		int32 Total = 0;
		int32 Offset = 0;
		TArray<uint8> Bytes;
	};

	void PumpContent(int32 MaxChunks)
	{
		ADFSimLink* Target = Link.Get();
		for (int32 Count = 0; Target != nullptr && Count < MaxChunks && !ContentOut.IsEmpty(); ++Count)
		{
			const FContentChunk& Chunk = ContentOut[0];
			Target->ClientContentChunk(Chunk.ContentId, Chunk.Total, Chunk.Offset, Chunk.Bytes);
			ContentOut.RemoveAt(0);
		}
	}

	TArray<FContentChunk> ContentOut;

	TWeakObjectPtr<ADFSimLink> Link;
	TWeakObjectPtr<AController> Controller;
	uint16 Player = 0;

	bool bTransferring = false;
	TArray<TArray<uint8>> Chunks;
	int32 NextChunk = 0;
	int32 Offset = 0;

private:
	struct FHeld
	{
		bool bControl = false;
		bool bActive = false;
		uint32 FromTick = 0;
		uint16 From = 0;
		TArray<uint8> Bytes;
	};

	void Send(const FHeld& Held)
	{
		if (bTransferring)
		{
			Waiting.Add(Held);
		}
		else
		{
			Dispatch(Held);
		}
	}

	void Dispatch(const FHeld& Held)
	{
		if (ADFSimLink* Target = Link.Get())
		{
			if (Held.bControl)
			{
				Target->ClientSetPlayerActive(Held.From, Held.bActive, static_cast<int32>(Held.FromTick));
			}
			else
			{
				Target->ClientReceiveMessage(Held.From, Held.Bytes);
			}
		}
	}

	TArray<FHeld> Waiting;
};

// The relay's way to the host's own game
class UDFSimNetworkSubsystem::FHostPort : public IDFSimRelayPort
{
public:
	explicit FHostPort(UDFSimSubsystem& InSim) : Sim(&InSim) {}

	virtual void Deliver(uint16 From, TConstArrayView<uint8> Message) override
	{
		if (UDFSimSubsystem* Target = Sim.Get())
		{
			(void)Target->ReceiveMessage(From, Message);
		}
	}

private:
	TWeakObjectPtr<UDFSimSubsystem> Sim;
};

// The host's game sends through the relay as player 0
class UDFSimNetworkSubsystem::FHostTransport : public IDFSimTransport
{
public:
	explicit FHostTransport(FDFSimRelay& InRelay) : Relay(&InRelay) {}

	virtual void SendToOthers(TConstArrayView<uint8> Message) override { Relay->Forward(0, Message); }

private:
	FDFSimRelay* Relay;
};

// A remote peer's game sends to the host over its link
class UDFSimNetworkSubsystem::FLinkTransport : public IDFSimTransport
{
public:
	explicit FLinkTransport(ADFSimLink& InLink) : Link(&InLink) {}

	virtual void SendToOthers(TConstArrayView<uint8> Message) override
	{
		if (ADFSimLink* Target = Link.Get())
		{
			Target->ServerSendMessage(TArray<uint8>(Message.GetData(), Message.Num()));
		}
	}

private:
	TWeakObjectPtr<ADFSimLink> Link;
};

// A game a peer has been told of and cannot start yet, because it waits for content from the host (and, for a game in progress, for the rest of the bundle)
class UDFSimNetworkSubsystem::FPendingJoin
{
public:
	struct FHeld
	{
		bool bControl = false;
		bool bActive = false;
		uint32 FromTick = 0;
		uint16 From = 0;
		TArray<uint8> Bytes;
	};

	bool bLate = false;
	uint16 LocalPlayer = 0;
	FDFSimSessionParams Params;

	// The content not here yet, and the chunks of what is coming
	TArray<int64> Missing;
	TMap<int64, TUniquePtr<DFSim::FBlobAssembler>> Assemblers;

	// A game in progress: its bundle, once all of it is here
	TArray<uint8> Bundle;
	bool bBundleReady = false;

	// What the other peers sent meanwhile, in order
	TArray<FHeld> Held;
};

void UDFSimNetworkSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PostLoginHandle = FGameModeEvents::OnGameModePostLoginEvent().AddUObject(this, &UDFSimNetworkSubsystem::OnPostLogin);
	LogoutHandle = FGameModeEvents::OnGameModeLogoutEvent().AddUObject(this, &UDFSimNetworkSubsystem::OnLogout);
}

void UDFSimNetworkSubsystem::Deinitialize()
{
	FGameModeEvents::OnGameModePostLoginEvent().Remove(PostLoginHandle);
	FGameModeEvents::OnGameModeLogoutEvent().Remove(LogoutHandle);
	StopHosting();
	Super::Deinitialize();
}

TStatId UDFSimNetworkSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDFSimNetworkSubsystem, STATGROUP_Tickables);
}

bool UDFSimNetworkSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDFSimNetworkSubsystem::Tick(float DeltaTime)
{
	if (!Relay.IsValid() || !bStarted)
	{
		return;
	}
	const UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld());
	const DFSim::FLockstepClient* Client = Sim != nullptr ? Sim->GetClient() : nullptr;
	if (Client != nullptr)
	{
		// The empty seats send nothing themselves: the host sends their empty input for every tick it has issued its own
		if (Client->GetNextIssue() > 0)
		{
			const int32 Played = Relay->ProxyEmpty(Client->GetNextIssue() - 1);
			if (Played > 0)
			{
				UE_LOG(LogDFSimNet, VeryVerbose, TEXT("Tick %u: sent %d empty inputs for seats nobody plays"), Client->GetTick(), Played);
			}
		}
		// A player who joins from now on starts at this tick or later
		Relay->PruneBefore(Client->GetTick());
	}
	PumpTransfers();
}

void UDFSimNetworkSubsystem::SetContentTransfer(FDFSimMissingContent InMissing, FDFSimContentSupplier InSupplier, FDFSimContentReceiver InReceiver)
{
	MissingContent = MoveTemp(InMissing);
	ContentSupplier = MoveTemp(InSupplier);
	ContentReceiver = MoveTemp(InReceiver);
}

bool UDFSimNetworkSubsystem::HostSession(const FDFSimSessionParams& Params)
{
	UWorld* World = GetWorld();
	UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(World);
	if (World == nullptr || Sim == nullptr || World->GetNetMode() != NM_ListenServer || Relay.IsValid() || !Factory || !Params.IsValid())
	{
		UE_LOG(LogDFSimNet, Warning, TEXT("Could not host a session: %s"),
			World == nullptr || Sim == nullptr			 ? TEXT("no world or simulation subsystem")
				: World->GetNetMode() != NM_ListenServer ? TEXT("this is not a listen server")
				: Relay.IsValid()						 ? TEXT("already hosting")
				: !Factory								 ? TEXT("no simulation factory set")
														 : TEXT("bad session parameters"));
		return false;
	}
	UE_LOG(LogDFSimNet, Log, TEXT("Hosting a session: %d seats, starts with %d players, %d ticks a second, input delay %d, checksum every %d ticks"), Params.PlayerCount, Params.PlayersToStart(),
		Params.TickRate, Params.InputDelay, Params.ChecksumInterval);

	HostParams = Params;
	bStarted = false;
	Relay = MakeUnique<FDFSimRelay>(static_cast<uint16>(Params.PlayerCount), static_cast<uint32>(Params.InputDelay));
	Ledger = MakeUnique<FDFSimSeatLedger>(Params.PlayerCount);
	LocalPort = MakeUnique<FHostPort>(*Sim);
	const int32 HostPlayer = Relay->Join(*LocalPort);
	check(HostPlayer == 0);

	// Players who connected before the host got here
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* Controller = It->Get(); Controller != nullptr && !Controller->IsLocalController())
		{
			AddRemotePlayer(*Controller);
		}
	}
	if (!bStarted && Relay->NumJoined() >= Params.PlayersToStart())
	{
		StartGame();
	}
	return true;
}

void UDFSimNetworkSubsystem::StopHosting()
{
	if (Relay.IsValid())
	{
		UE_LOG(LogDFSimNet, Log, TEXT("Stopped hosting, with %d remote players"), RemotePorts.Num());
	}
	if (UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld()); Sim != nullptr && Relay.IsValid())
	{
		Sim->StopSession();
	}
	for (const TUniquePtr<FRemotePort>& Port : RemotePorts)
	{
		if (ADFSimLink* Link = Port->Link.Get())
		{
			Link->Destroy();
		}
	}
	Relay.Reset();
	Ledger.Reset();
	LocalPort.Reset();
	RemotePorts.Reset();
	bStarted = false;
}

void UDFSimNetworkSubsystem::ForwardFromLink(ADFSimLink& Link, TConstArrayView<uint8> Message)
{
	// The player is the one this link was given to, whatever the message says
	for (const TUniquePtr<FRemotePort>& Port : RemotePorts)
	{
		if (Port->Link.Get() == &Link)
		{
			const ERelayResult Result = Relay->Forward(Port->Player, Message);
			if (Result != ERelayResult::Forwarded)
			{
				UE_LOG(LogDFSimNet, Warning, TEXT("Dropped a message of player %d (relay result %d)"), Port->Player, static_cast<int32>(Result));
			}
			else
			{
				UE_LOG(LogDFSimNet, VeryVerbose, TEXT("Relayed a message of %d bytes from player %d"), Message.Num(), Port->Player);
			}
			return;
		}
	}
}

void UDFSimNetworkSubsystem::BeginClientSession(ADFSimLink& Link, uint16 LocalPlayer, const FDFSimSessionParams& Params)
{
	UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld());
	if (Sim == nullptr || !Factory || !Params.IsValid() || LocalPlayer >= Params.PlayerCount)
	{
		UE_LOG(LogDFSimNet, Error, TEXT("The host started a game but this peer cannot join it: set the simulation factory before the host starts"));
		return;
	}
	UE_LOG(LogDFSimNet, Log, TEXT("The host started the game: this peer is player %d of %d"), LocalPlayer, Params.PlayerCount);
	if (!WaitForContent(Link, false, LocalPlayer, Params))
	{
		StartClient(Link, LocalPlayer, Params);
	}
}

void UDFSimNetworkSubsystem::StartClient(ADFSimLink& Link, uint16 LocalPlayer, const FDFSimSessionParams& Params)
{
	TUniquePtr<DFSim::ISimulation> Simulation = Factory(Params);
	if (!Simulation.IsValid())
	{
		UE_LOG(LogDFSimNet, Error, TEXT("This peer cannot build the host's game, so it does not play it (the factory said why above: for the factory game, a mod it lacks)"));
		return;
	}
	UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld());
	if (Sim == nullptr || !Sim->StartSession(Params.ToConfig(LocalPlayer), MoveTemp(Simulation), MakeShared<FLinkTransport>(Link)))
	{
		UE_LOG(LogDFSimNet, Error, TEXT("Could not start the session: one is running already"));
	}
}

bool UDFSimNetworkSubsystem::WaitForContent(ADFSimLink& Link, bool bLate, uint16 LocalPlayer, const FDFSimSessionParams& Params)
{
	Pending.Reset();
	if (!MissingContent || !ContentReceiver)
	{
		return false;
	}
	TArray<int64> Missing = MissingContent(Params);
	if (Missing.IsEmpty())
	{
		return false;
	}
	Pending = MakeUnique<FPendingJoin>();
	Pending->bLate = bLate;
	Pending->LocalPlayer = LocalPlayer;
	Pending->Params = Params;
	Pending->Missing = MoveTemp(Missing);
	UE_LOG(LogDFSimNet, Log, TEXT("This peer lacks %d of the host's mods: asking the host for them"), Pending->Missing.Num());
	for (const int64 ContentId : Pending->Missing)
	{
		Link.ServerRequestContent(ContentId);
	}
	return true;
}

void UDFSimNetworkSubsystem::TryFinishPending(ADFSimLink& Link)
{
	if (!Pending.IsValid() || !Pending->Missing.IsEmpty() || (Pending->bLate && !Pending->bBundleReady))
	{
		return;
	}
	// From here on what arrives goes to the game, so what was held goes first
	const TUniquePtr<FPendingJoin> Done = MoveTemp(Pending);
	UE_LOG(LogDFSimNet, Log, TEXT("The host's mods are here: the game starts on this peer (%d messages were held)"), Done->Held.Num());
	if (Done->bLate)
	{
		CompleteLateJoin(Link, Done->Params, Done->Bundle);
	}
	else
	{
		StartClient(Link, Done->LocalPlayer, Done->Params);
	}
	if (UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld()))
	{
		for (const FPendingJoin::FHeld& Held : Done->Held)
		{
			if (Held.bControl)
			{
				Sim->SetPlayerActive(Held.From, Held.bActive, Held.FromTick);
			}
			else
			{
				(void)Sim->ReceiveMessage(Held.From, Held.Bytes);
			}
		}
	}
}

void UDFSimNetworkSubsystem::ReceiveFromHost(ADFSimLink& Link, uint16 From, const TArray<uint8>& Message)
{
	if (Pending.IsValid())
	{
		FPendingJoin::FHeld& Held = Pending->Held.AddDefaulted_GetRef();
		Held.From = From;
		Held.Bytes = Message;
	}
	else if (UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld()))
	{
		(void)Sim->ReceiveMessage(From, Message);
	}
}

void UDFSimNetworkSubsystem::SetActiveFromHost(ADFSimLink& Link, uint16 Seat, bool bActive, uint32 FromTick)
{
	if (Pending.IsValid())
	{
		FPendingJoin::FHeld& Held = Pending->Held.AddDefaulted_GetRef();
		Held.bControl = true;
		Held.From = Seat;
		Held.bActive = bActive;
		Held.FromTick = FromTick;
	}
	else if (UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld()))
	{
		Sim->SetPlayerActive(Seat, bActive, FromTick);
	}
}

void UDFSimNetworkSubsystem::SendContent(ADFSimLink& Link, int64 ContentId)
{
	FRemotePort* Port = nullptr;
	for (const TUniquePtr<FRemotePort>& Candidate : RemotePorts)
	{
		if (Candidate->Link.Get() == &Link)
		{
			Port = Candidate.Get();
		}
	}
	if (Port == nullptr)
	{
		return;
	}
	if (Port->ContentOut.ContainsByPredicate([ContentId](const FRemotePort::FContentChunk& Chunk) { return Chunk.ContentId == ContentId; }))
	{
		return;
	}
	// Only what the host's own game names, which the game decides: a peer cannot make the host hand out whatever it has
	TArray<uint8> Bytes;
	if (!ContentSupplier || !ContentSupplier(HostParams, ContentId, Bytes) || Bytes.IsEmpty() || Bytes.Num() > MaxContentSize)
	{
		UE_LOG(LogDFSimNet, Warning, TEXT("Player %d asked for content %016llx, which the host cannot give: refused"), Port->Player, static_cast<uint64>(ContentId));
		Link.ClientContentRefused(ContentId);
		return;
	}
	TArray<TArray<uint8>> Chunks;
	DFSim::SplitBlob(Bytes, ChunkSize, Chunks);
	int32 Offset = 0;
	for (TArray<uint8>& Chunk : Chunks)
	{
		FRemotePort::FContentChunk& Out = Port->ContentOut.AddDefaulted_GetRef();
		Out.ContentId = ContentId;
		Out.Total = Bytes.Num();
		Out.Offset = Offset;
		Offset += Chunk.Num();
		Out.Bytes = MoveTemp(Chunk);
	}
	UE_LOG(LogDFSimNet, Log, TEXT("Sending content %016llx (%d bytes) to player %d"), static_cast<uint64>(ContentId), Bytes.Num(), Port->Player);
}

void UDFSimNetworkSubsystem::ReceiveContentChunk(ADFSimLink& Link, int64 ContentId, int32 TotalBytes, int32 Offset, const TArray<uint8>& Bytes)
{
	if (!Pending.IsValid() || !Pending->Missing.Contains(ContentId) || !ContentReceiver)
	{
		return;
	}
	TUniquePtr<DFSim::FBlobAssembler>& Assembler = Pending->Assemblers.FindOrAdd(ContentId);
	if (!Assembler.IsValid())
	{
		Assembler = MakeUnique<DFSim::FBlobAssembler>(static_cast<uint32>(FMath::Max(TotalBytes, 0)), static_cast<uint32>(MaxContentSize));
	}
	if (Offset < 0 || !Assembler->Add(static_cast<uint32>(Offset), Bytes.GetData(), Bytes.Num()))
	{
		UE_LOG(LogDFSimNet, Error, TEXT("A piece of content %016llx is out of place or too big: this peer cannot play the host's game"), static_cast<uint64>(ContentId));
		Pending.Reset();
		return;
	}
	if (!Assembler->IsComplete())
	{
		return;
	}
	FString Error;
	TArray<int64> More;
	if (!ContentReceiver(ContentId, Assembler->GetBytes(), More, Error))
	{
		UE_LOG(LogDFSimNet, Error, TEXT("The content %016llx the host sent is not acceptable (%s): this peer cannot play the host's game"), static_cast<uint64>(ContentId), *Error);
		Pending.Reset();
		return;
	}
	UE_LOG(LogDFSimNet, Log, TEXT("Received content %016llx from the host (%d bytes)"), static_cast<uint64>(ContentId), TotalBytes);
	Pending->Assemblers.Remove(ContentId);
	Pending->Missing.Remove(ContentId);
	// What this content showed is needed as well (a mod's data names its art): asked for before the game can start
	for (const int64 MoreId : More)
	{
		if (!Pending->Missing.Contains(MoreId))
		{
			Pending->Missing.Add(MoreId);
			Link.ServerRequestContent(MoreId);
		}
	}
	TryFinishPending(Link);
}

void UDFSimNetworkSubsystem::ContentRefused(ADFSimLink& Link, int64 ContentId)
{
	if (Pending.IsValid() && Pending->Missing.Contains(ContentId))
	{
		UE_LOG(LogDFSimNet, Error, TEXT("The host cannot give the content %016llx: this peer cannot play its game"), static_cast<uint64>(ContentId));
		Pending.Reset();
	}
}

void UDFSimNetworkSubsystem::BeginLateJoin(ADFSimLink& Link, const FDFSimSessionParams& Params, int32 TotalBytes)
{
	Incoming.Reset();
	Pending.Reset();
	if (!Factory || !Params.IsValid() || TotalBytes <= 0)
	{
		UE_LOG(LogDFSimNet, Error, TEXT("The host is sending a game in progress but this peer cannot join it: no simulation factory, or a bad description"));
		return;
	}
	Incoming = MakeUnique<DFSim::FBlobAssembler>(static_cast<uint32>(TotalBytes), MaxBundleSize);
	IncomingParams = Params;
	UE_LOG(LogDFSimNet, Log, TEXT("The host is sending the game in progress: %d bytes to receive"), TotalBytes);
	if (!Incoming->IsValid())
	{
		UE_LOG(LogDFSimNet, Error, TEXT("The game in progress is too big to join (%d bytes)"), TotalBytes);
		Incoming.Reset();
		return;
	}
	// The bundle is on its way; so are the mods this peer lacks, if there are any
	(void)WaitForContent(Link, true, 0, Params);
}

void UDFSimNetworkSubsystem::ReceiveLateJoinChunk(ADFSimLink& Link, int32 Offset, const TArray<uint8>& Bytes)
{
	if (!Incoming.IsValid())
	{
		return;
	}
	UE_LOG(LogDFSimNet, Verbose, TEXT("Received %d bytes of the game in progress at offset %d"), Bytes.Num(), Offset);
	if (Offset < 0 || !Incoming->Add(static_cast<uint32>(Offset), Bytes.GetData(), Bytes.Num()))
	{
		UE_LOG(LogDFSimNet, Error, TEXT("A piece of the game in progress is out of place: cannot join"));
		Incoming.Reset();
		return;
	}
	if (Incoming->IsComplete())
	{
		FinishLateJoin(Link);
	}
}

void UDFSimNetworkSubsystem::FinishLateJoin(ADFSimLink& Link)
{
	const FDFSimSessionParams Params = IncomingParams;
	const TArray<uint8> Bytes = Incoming->GetBytes();
	Incoming.Reset();
	if (Pending.IsValid() && Pending->bLate)
	{
		// The mods may still be on their way: the game joins when they are all here
		Pending->Bundle = Bytes;
		Pending->bBundleReady = true;
		TryFinishPending(Link);
		return;
	}
	CompleteLateJoin(Link, Params, Bytes);
}

void UDFSimNetworkSubsystem::CompleteLateJoin(ADFSimLink& Link, const FDFSimSessionParams& Params, const TArray<uint8>& Bytes)
{
	DFSim::FByteReader Reader(Bytes);
	DFSim::FLateJoinBundle Bundle;
	const bool bRead = DFSim::FLateJoinBundle::Read(Reader, Bundle);

	TUniquePtr<DFSim::ISimulation> Simulation = bRead ? Factory(Params) : nullptr;
	if (bRead && !Simulation.IsValid())
	{
		UE_LOG(LogDFSimNet, Error, TEXT("This peer cannot build the host's game, so it does not join it (the factory said why above: for the factory game, a mod it lacks)"));
		return;
	}
	UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld());
	if (!bRead || Sim == nullptr || Bundle.Player >= Params.PlayerCount || !Sim->StartLateJoinedSession(Params.ToConfig(Bundle.Player), MoveTemp(Simulation), MakeShared<FLinkTransport>(Link), Bundle))
	{
		UE_LOG(LogDFSimNet, Error, TEXT("Could not join the game in progress: the bundle is damaged or does not match this peer's simulation"));
		return;
	}
	UE_LOG(LogDFSimNet, Log, TEXT("Joined the game in progress as player %d at tick %u"), Bundle.Player, Bundle.Snapshot.Tick);
}

void UDFSimNetworkSubsystem::OnPostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	if (GameMode != nullptr && GameMode->GetWorld() == GetWorld() && NewPlayer != nullptr && Relay.IsValid() && !NewPlayer->IsLocalController())
	{
		AddRemotePlayer(*NewPlayer);
		if (!bStarted && Relay->NumJoined() >= HostParams.PlayersToStart())
		{
			StartGame();
		}
	}
}

void UDFSimNetworkSubsystem::OnLogout(AGameModeBase* GameMode, AController* Exiting)
{
	if (GameMode == nullptr || GameMode->GetWorld() != GetWorld() || !Relay.IsValid())
	{
		return;
	}
	for (int32 Index = RemotePorts.Num() - 1; Index >= 0; --Index)
	{
		if (RemotePorts[Index]->Controller.Get() == Exiting)
		{
			const uint16 Seat = RemotePorts[Index]->Player;
			UE_LOG(LogDFSimNet, Warning, TEXT("Player %d left: the host plays their seat empty %s"), Seat,
				Ledger.IsValid() && Ledger->IsKept(Seat) ? TEXT("and keeps it for them") : TEXT("until somebody joins"));
			RemovePort(Index);
		}
	}
}

void UDFSimNetworkSubsystem::AddRemotePlayer(APlayerController& Controller)
{
	const FString PlayerId = IdOf(Controller);
	const FString Who = PlayerId.IsEmpty() ? FString(TEXT("anonymous")) : PlayerId.Left(8);
	const FDFSimSeatLedger::FAssignment Assignment = Ledger->Assign(PlayerId, [this](int32 Seat) { return Relay->IsOccupied(static_cast<uint16>(Seat)); });
	if (Assignment.Seat == INDEX_NONE)
	{
		UE_LOG(LogDFSimNet, Warning, TEXT("Player %s cannot join: no seat is free for them (%d seats, %d taken, %d kept for players who are away)"), *Who, Relay->NumSeats(), Relay->NumJoined(),
			NumKeptSeats());
		Kick(Controller, NSLOCTEXT("DFSim", "NoFreeSeat", "The game has no free seat for you."));
		return;
	}

	// The same player is still connected through an older connection: the new one replaces it
	if (Relay->IsOccupied(static_cast<uint16>(Assignment.Seat)))
	{
		const int32 Index = RemotePorts.IndexOfByPredicate([&Assignment](const TUniquePtr<FRemotePort>& Port) { return Port->Player == Assignment.Seat; });
		if (Index == INDEX_NONE)
		{
			UE_LOG(LogDFSimNet, Warning, TEXT("Player %s cannot join: seat %d is taken by the host"), *Who, Assignment.Seat);
			Kick(Controller, NSLOCTEXT("DFSim", "SeatTaken", "Your seat is taken."));
			return;
		}
		UE_LOG(LogDFSimNet, Warning, TEXT("Player %s connects again: the old connection of seat %d is dropped"), *Who, Assignment.Seat);
		if (AController* Old = RemotePorts[Index]->Controller.Get())
		{
			Kick(*Old, NSLOCTEXT("DFSim", "Replaced", "You connected again from somewhere else."));
		}
		RemovePort(Index);
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = &Controller;
	ADFSimLink* Link = GetWorld()->SpawnActor<ADFSimLink>(ADFSimLink::StaticClass(), SpawnParams);
	if (Link == nullptr)
	{
		return;
	}
	TUniquePtr<FRemotePort> Port = MakeUnique<FRemotePort>(*Link, Controller);
	const int32 Player = Relay->Join(*Port, Assignment.Seat);
	check(Player == Assignment.Seat);
	Port->Player = static_cast<uint16>(Player);
	Ledger->Claim(Player, PlayerId);
	UE_LOG(LogDFSimNet, Log, TEXT("%s (player %s) %s seat %d (%d of %d seats taken)"), *GetNameSafe(&Controller), *Who, Assignment.bReturning ? TEXT("returns to their") : TEXT("connected and takes"),
		Player, Relay->NumJoined(), Relay->NumSeats());
	FRemotePort& Added = *Port;
	RemotePorts.Add(MoveTemp(Port));

	if (bStarted)
	{
		SendLateJoin(Added);
	}
}

void UDFSimNetworkSubsystem::RemovePort(int32 Index)
{
	const uint16 Seat = RemotePorts[Index]->Player;
	Relay->Leave(Seat);
	if (ADFSimLink* Link = RemotePorts[Index]->Link.Get())
	{
		Link->Destroy();
	}
	RemotePorts.RemoveAt(Index);
	if (bStarted)
	{
		SetSeatActive(Seat, false);
	}
}

void UDFSimNetworkSubsystem::Kick(AController& Controller, const FText& Reason) const
{
	APlayerController* Player = Cast<APlayerController>(&Controller);
	const UWorld* World = GetWorld();
	AGameModeBase* GameMode = World != nullptr ? World->GetAuthGameMode() : nullptr;
	if (Player != nullptr && GameMode != nullptr && GameMode->GameSession != nullptr)
	{
		GameMode->GameSession->KickPlayer(Player, Reason);
	}
}

FString UDFSimNetworkSubsystem::IdOf(const APlayerController& Controller) const
{
	const UNetConnection* Connection = Controller.GetNetConnection();
	return Connection != nullptr ? DFSimIdentity::IdFromURL(Connection->RequestURL) : FString();
}

bool UDFSimNetworkSubsystem::ReleaseSeat(uint16 Seat)
{
	if (!Ledger.IsValid() || !Relay.IsValid() || Relay->IsOccupied(Seat) || !Ledger->Release(Seat))
	{
		return false;
	}
	UE_LOG(LogDFSimNet, Log, TEXT("Seat %d is released: it is no longer kept for the player who left"), Seat);
	return true;
}

int32 UDFSimNetworkSubsystem::NumKeptSeats() const
{
	int32 Count = 0;
	if (Ledger.IsValid() && Relay.IsValid())
	{
		for (int32 Seat = 0; Seat < Ledger->NumSeats(); ++Seat)
		{
			Count += Ledger->IsKept(Seat) && !Relay->IsOccupied(static_cast<uint16>(Seat)) ? 1 : 0;
		}
	}
	return Count;
}

void UDFSimNetworkSubsystem::StartGame()
{
	bStarted = true;
	UE_LOG(LogDFSimNet, Log, TEXT("Starting the game with %d of %d seats taken"), Relay->NumJoined(), Relay->NumSeats());

	// The peers hear that the game starts before they hear from anybody's game
	for (const TUniquePtr<FRemotePort>& Port : RemotePorts)
	{
		if (ADFSimLink* Link = Port->Link.Get())
		{
			Link->ClientBeginSession(Port->Player, HostParams);
			UE_LOG(LogDFSimNet, Verbose, TEXT("Told player %d to start"), Port->Player);
		}
	}

	UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld());
	if (Sim == nullptr || !Sim->StartSession(HostParams.ToConfig(0), Factory(HostParams), MakeShared<FHostTransport>(*Relay)))
	{
		UE_LOG(LogDFSimNet, Error, TEXT("The host could not start its own session"));
		return;
	}

	// The seats nobody sits in are not waited for
	for (int32 Seat = 0; Seat < Relay->NumSeats(); ++Seat)
	{
		if (!Relay->IsOccupied(static_cast<uint16>(Seat)))
		{
			SetSeatActive(static_cast<uint16>(Seat), false);
		}
	}
}

void UDFSimNetworkSubsystem::SendLateJoin(FRemotePort& Port)
{
	ADFSimLink* Link = Port.Link.Get();
	UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld());
	const DFSim::FLockstepClient* Client = Sim != nullptr ? Sim->GetClient() : nullptr;
	if (Link == nullptr || Client == nullptr || Sim->GetSimulation() == nullptr)
	{
		return;
	}

	// The simulation as it stands between ticks, and what the others have sent for this tick and later
	const DFSim::FLateJoinBundle Bundle = MakeLateJoinBundle(*Relay, *Sim->GetSimulation(), HostParams.SimVersion, Port.Player);
	UE_LOG(LogDFSimNet, Verbose, TEXT("Captured a snapshot for player %d: tick %u, hash %016llx, %d bytes of state; they issue from tick %u"), Port.Player, Bundle.Snapshot.Tick, Bundle.Snapshot.Hash,
		Bundle.Snapshot.State.Num(), Bundle.NextIssue);

	DFSim::FByteWriter Writer;
	Bundle.Write(Writer);
	if (static_cast<uint32>(Writer.Bytes.Num()) > MaxBundleSize)
	{
		UE_LOG(LogDFSimNet, Warning, TEXT("The game in progress is too big to send (%d bytes); the player takes no part in it"), Writer.Bytes.Num());
		Relay->Leave(Port.Player);
		Link->Destroy();
		RemotePorts.RemoveAll([&Port](const TUniquePtr<FRemotePort>& Other) { return Other.Get() == &Port; });
		return;
	}

	UE_LOG(LogDFSimNet, Log, TEXT("Player %d joins at tick %u: %d bytes of snapshot and %d messages"), Port.Player, Bundle.Snapshot.Tick, Writer.Bytes.Num(), Bundle.Messages.Num());
	DFSim::SplitBlob(Writer.Bytes, ChunkSize, Port.Chunks);
	Port.NextChunk = 0;
	Port.Offset = 0;
	Port.bTransferring = true;
	Link->ClientBeginLateJoin(HostParams, Writer.Bytes.Num());

	// Their first hash is for the first checkpoint after the snapshot's tick
	SetSeatActive(Port.Player, true, Bundle.Snapshot.Tick);
}

void UDFSimNetworkSubsystem::SetSeatActive(uint16 Seat, bool bActive, uint32 FromTick)
{
	UE_LOG(LogDFSimNet, Verbose, TEXT("Seat %d is %s: telling every peer"), Seat, bActive ? TEXT("taken") : TEXT("empty"));
	if (UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld()))
	{
		Sim->SetPlayerActive(Seat, bActive, FromTick);
	}
	for (const TUniquePtr<FRemotePort>& Port : RemotePorts)
	{
		// The peer that took the seat learns who plays from its bundle
		if (Port->Player != Seat || !bActive)
		{
			Port->SetSeatActive(Seat, bActive, FromTick);
		}
	}
}

void UDFSimNetworkSubsystem::PumpTransfers()
{
	for (const TUniquePtr<FRemotePort>& Port : RemotePorts)
	{
		Port->Pump(ChunksPerFrame);
		Port->PumpContent(ChunksPerFrame);
	}
}
