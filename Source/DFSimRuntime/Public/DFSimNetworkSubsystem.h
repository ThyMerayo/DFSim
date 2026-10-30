// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DFSimRelay.h"
#include "DFSimSessionParams.h"
#include "Lockstep/Simulation.h"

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
// every peer to all the others (FDFSimRelay); the game starts when PlayerCount players have joined, on all peers at
// once.
//
// On every peer, once, before the game starts:
//   Network->SetSimulationFactory([](const FDFSimSessionParams& Params) { return MakeUnique<MySim>(Params.Seed); });
// On the host, which must be a listen server (the host plays; dedicated servers are not supported):
//   Network->HostSession(Params);
// Peers just connect the usual way. Then each peer queues its commands on its UDFSimSubsystem.
//
// A player who leaves ends the game for the others: lockstep cannot go on without someone's input, and the peers
// wait for it. Rejoining and late join need a snapshot of the simulation and are not supported yet.
UCLASS()
class DFSIMRUNTIME_API UDFSimNetworkSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void SetSimulationFactory(FDFSimSimulationFactory InFactory) { Factory = MoveTemp(InFactory); }

	// Starts waiting for players. False when this is not a listen server, a game is being hosted already, there is no
	// factory or the parameters cannot run a game.
	bool HostSession(const FDFSimSessionParams& Params);

	void StopHosting();

	[[nodiscard]] bool IsHosting() const { return Relay.IsValid(); }

	// How many players have joined so far, the host included; zero when not hosting
	[[nodiscard]] int32 NumJoined() const { return Relay.IsValid() ? Relay->NumJoined() : 0; }

	// For the link: a message that arrived from that peer's connection
	void ForwardFromLink(ADFSimLink& Link, TConstArrayView<uint8> Message);

	// For the link: the host says the game starts
	void BeginClientSession(ADFSimLink& Link, uint16 LocalPlayer, const FDFSimSessionParams& Params);

	// UWorldSubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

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
	void StartGame();

	FDFSimSimulationFactory Factory;
	FDFSimSessionParams HostParams;

	// Host side. Declared in destruction order: the relay points to the ports.
	TArray<TUniquePtr<FRemotePort>> RemotePorts;
	TUniquePtr<FHostPort> LocalPort;
	TUniquePtr<FDFSimRelay> Relay;
	bool bStarted = false;

	FDelegateHandle PostLoginHandle;
	FDelegateHandle LogoutHandle;
};
