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

	FDFSimSimulationFactory Factory;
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

	FDelegateHandle PostLoginHandle;
	FDelegateHandle LogoutHandle;
};
