// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DFSimRelay.h"
#include "DFSimSeatLedger.h"
#include "DFSimSessionParams.h"
#include "Lockstep/Simulation.h"
#include "Snapshot/BlobTransfer.h"

#include "DFSimNetworkSubsystem.generated.h"

class ADFSimLink;
class AController;
class AGameModeBase;
class APlayerController;
class UDFSimSubsystem;

// Builds the simulation of a game from its parameters; every peer must build the same one
using FDFSimSimulationFactory = TFunction<TUniquePtr<DFSim::ISimulation>(const FDFSimSessionParams&)>;

// Content a game names and a peer may not have (the factory game's mods), which the peer asks the host for. A content id is a number the game gives meaning to.
// On a peer: which of the content ids a game names it lacks. On the host: the bytes of a content id, or false when it has none to give. On a peer: keeps the
// bytes the host sent, or false, with the reason, when they are not acceptable.
using FDFSimMissingContent = TFunction<TArray<int64>(const FDFSimSessionParams&)>;
using FDFSimContentSupplier = TFunction<bool(const FDFSimSessionParams& Params, int64 ContentId, TArray<uint8>& OutBytes)>;
using FDFSimContentReceiver = TFunction<bool(int64 ContentId, TConstArrayView<uint8> Bytes, TArray<int64>& OutMore, FString& OutError)>;

// Connects a UDFSimSubsystem to the other peers of a listen-server game through the engine's own networking, so it
// works on whatever the engine connects over, on every platform. The host is player 0 and relays the messages of
// every peer to all the others (FDFSimRelay).
//
// On every peer, once, before the game starts:
//   Network->SetSimulationFactory([](const FDFSimSessionParams& Params) { return MakeUnique<MySim>(Params.Seed); });
// On the host, which must be a listen server (the host plays; dedicated servers are not supported):
//   Network->HostSession(Params);
// Peers just connect the usual way. Then each peer queues its commands on its UDFSimSubsystem.
//
// The game has PlayerCount seats and starts when Params.PlayersToStart() players have joined, on all peers at once.
// A seat nobody plays is not waited for: the host sends its empty input, so the game goes on when a player leaves and
// before the missing ones have arrived. A player who connects while the game runs, or comes back, takes an empty seat:
// the host sends them a snapshot of the simulation with the messages they missed (FLateJoinBundle), in paced chunks,
// and they continue from there level with the others. A player who has identified themselves (DFSimIdentity) keeps their
// seat when they leave: they get it back when they return, and nobody else is given it until the host releases it
// (ReleaseSeat). A player who connects when no seat is free for them is refused.
//
// A game may name content that a peer lacks (SetContentTransfer). A peer that has set it asks the host for each piece when the game starts, or when it joins one in
// progress, and waits for them: what the other peers send meanwhile is held and handed to its game in order once it starts. The host gives only the content
// its own game names, in the same paced chunks, and says so when it cannot.
UCLASS()
class DFSIMRUNTIME_API UDFSimNetworkSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// The join bundle is sent in pieces of this size, a few per frame, so that a big snapshot does not overrun the
	// connection's reliable buffer
	static constexpr int32 ChunkSize = 16 * 1024;
	static constexpr int32 ChunksPerFrame = 4;

	// A snapshot bigger than this is not sent: the player is refused instead
	static constexpr uint32 MaxBundleSize = 32 * 1024 * 1024;

	void SetSimulationFactory(FDFSimSimulationFactory InFactory) { Factory = MoveTemp(InFactory); }

	// On every peer, once, before the game starts. Without it a peer refuses a game that names content it lacks
	void SetContentTransfer(FDFSimMissingContent InMissing, FDFSimContentSupplier InSupplier, FDFSimContentReceiver InReceiver);

	// The most bytes of one piece of content, sent or accepted
	static constexpr int32 MaxContentSize = 64 * 1024 * 1024;

	// Starts waiting for players. False when this is not a listen server, a game is being hosted already, there is no
	// factory or the parameters cannot run a game.
	bool HostSession(const FDFSimSessionParams& Params);

	void StopHosting();

	[[nodiscard]] bool IsHosting() const { return Relay.IsValid(); }

	// Frees a seat that is kept for a player who left, so that the next player can take it. False when the seat is not
	// kept or somebody is in it.
	bool ReleaseSeat(uint16 Seat);

	// How many seats are kept for players who are away
	[[nodiscard]] int32 NumKeptSeats() const;

	// How many players are seated so far, the host included; zero when not hosting
	[[nodiscard]] int32 NumJoined() const { return Relay.IsValid() ? Relay->NumJoined() : 0; }

	// For the link: a message that arrived from that peer's connection
	void ForwardFromLink(ADFSimLink& Link, TConstArrayView<uint8> Message);

	// For the link: the host says the game starts
	void BeginClientSession(ADFSimLink& Link, uint16 LocalPlayer, const FDFSimSessionParams& Params);

	// For the link: a message, or a change of who plays a seat, that the host relays to this peer; held while the peer waits for content
	void ReceiveFromHost(ADFSimLink& Link, uint16 From, const TArray<uint8>& Message);
	void SetActiveFromHost(ADFSimLink& Link, uint16 Seat, bool bActive, uint32 FromTick);

	// For the link: a peer asks for a piece of content; the host sends it in chunks, or refuses it
	void SendContent(ADFSimLink& Link, int64 ContentId);

	// For the link: the host sends a chunk of the piece of content that was asked for, or refuses it
	void ReceiveContentChunk(ADFSimLink& Link, int64 ContentId, int32 TotalBytes, int32 Offset, const TArray<uint8>& Bytes);
	void ContentRefused(ADFSimLink& Link, int64 ContentId);

	// For the link: the host starts sending the bundle that joins this peer to a game in progress, and its chunks
	void BeginLateJoin(ADFSimLink& Link, const FDFSimSessionParams& Params, int32 TotalBytes);
	void ReceiveLateJoinChunk(ADFSimLink& Link, int32 Offset, const TArray<uint8>& Bytes);

	// UTickableWorldSubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	class FRemotePort;
	class FHostPort;
	class FHostTransport;
	class FLinkTransport;
	class FPendingJoin;

	void OnPostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);
	void OnLogout(AGameModeBase* GameMode, AController* Exiting);
	void AddRemotePlayer(APlayerController& Controller);
	void RemovePort(int32 Index);
	void Kick(AController& Controller, const FText& Reason) const;
	[[nodiscard]] FString IdOf(const APlayerController& Controller) const;
	void StartGame();
	void SendLateJoin(FRemotePort& Port);
	void SetSeatActive(uint16 Seat, bool bActive, uint32 FromTick = 0);
	void PumpTransfers();
	void FinishLateJoin(ADFSimLink& Link);
	void StartClient(ADFSimLink& Link, uint16 LocalPlayer, const FDFSimSessionParams& Params);
	void CompleteLateJoin(ADFSimLink& Link, const FDFSimSessionParams& Params, const TArray<uint8>& Bytes);
	bool WaitForContent(ADFSimLink& Link, bool bLate, uint16 LocalPlayer, const FDFSimSessionParams& Params);
	void TryFinishPending(ADFSimLink& Link);

	FDFSimSimulationFactory Factory;
	FDFSimMissingContent MissingContent;
	FDFSimContentSupplier ContentSupplier;
	FDFSimContentReceiver ContentReceiver;
	FDFSimSessionParams HostParams;

	// Host side. Declared in destruction order: the relay points to the ports.
	TArray<TUniquePtr<FRemotePort>> RemotePorts;
	TUniquePtr<FHostPort> LocalPort;
	TUniquePtr<FDFSimRelay> Relay;
	TUniquePtr<FDFSimSeatLedger> Ledger;
	bool bStarted = false;

	// Peer side: the bundle being received while joining late
	TUniquePtr<DFSim::FBlobAssembler> Incoming;
	FDFSimSessionParams IncomingParams;

	// Peer side: a game that waits for the content the host is sending
	TUniquePtr<FPendingJoin> Pending;

	FDelegateHandle PostLoginHandle;
	FDelegateHandle LogoutHandle;
};
