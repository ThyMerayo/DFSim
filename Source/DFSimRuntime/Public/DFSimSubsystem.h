// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "Lockstep/LockstepClient.h"
#include "Lockstep/Simulation.h"
#include "Snapshot/LateJoinBundle.h"

#include "DFSimSubsystem.generated.h"

class IDFSimTransport;

DECLARE_MULTICAST_DELEGATE_OneParam(FDFSimDesyncDelegate, const DFSim::FDesyncReport&);

// Runs a lockstep game inside a world: every frame it turns the elapsed time into whole simulation ticks and runs
// the ones every player's input is in for, sending and receiving the messages through a transport. The game gives
// it the simulation and the transport, queues its players' commands and reads the result out of the simulation.
//
// Frame time only decides when ticks run, never what they compute, so it is read as a float here and handed to the
// deterministic core as whole microseconds.
UCLASS()
class DFSIMRUNTIME_API UDFSimSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// Starts a game: Simulation must be at tick zero and built from the same seed on every peer. Returns false
	// when a session is already running or the configuration makes no sense.
	bool StartSession(const DFSim::FLockstepConfig& Config, TUniquePtr<DFSim::ISimulation> InSimulation, TSharedRef<IDFSimTransport> InTransport);

	// Joins a game in progress: restores the simulation from the bundle's snapshot and catches up with the messages in it.
	// False, with nothing started, when a session is running or the bundle does not restore.
	bool StartLateJoinedSession(const DFSim::FLockstepConfig& Config, TUniquePtr<DFSim::ISimulation> InSimulation, TSharedRef<IDFSimTransport> InTransport, const DFSim::FLateJoinBundle& Bundle);

	// Nobody plays that seat at the moment, or somebody does again; see FDFSimRelay
	void SetPlayerActive(uint16 Player, bool bActive, uint32 FromTick = 0);

	void StopSession();

	[[nodiscard]] bool IsSessionRunning() const { return Client.IsValid(); }

	// A command of the local player; it runs on every peer a few ticks later. False when there is no session or too
	// many commands are waiting to be sent. The builders and the bot do not look at the answer (a command that is not queued is one not made), so it is not
	// [[nodiscard]]; a caller that needs to know, as the one that times a click does, reads it.
	bool QueueCommand(const DFSim::FCommand& Command);

	// For the transport, with the player the message came from; see IDFSimTransport
	DFSim::EReceiveResult ReceiveMessage(uint16 From, TConstArrayView<uint8> Message);

	// What Tick does, with the time in seconds, so a test or a custom loop can drive the session itself
	void AdvanceSession(double DeltaSeconds);

	// Null when no session is running. The simulation is the one passed to StartSession; read it from the game
	// thread only, between frames.
	[[nodiscard]] const DFSim::FLockstepClient* GetClient() const { return Client.Get(); }
	[[nodiscard]] DFSim::ISimulation* GetSimulation() const { return Simulation.Get(); }

	// Fired once, when the peers' checksums disagree and the session halts, with the first report: where it happened.
	// The suspects may still be empty then; read the final report from GetClient()->GetDesyncDetector() once the other
	// peers' hashes are in.
	FDFSimDesyncDelegate OnDesync;

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

private:
	void BroadcastDesyncOnce();

	// Declared in destruction order: the client points to the simulation
	TUniquePtr<DFSim::ISimulation> Simulation;
	TSharedPtr<IDFSimTransport> Transport;
	TUniquePtr<DFSim::FLockstepClient> Client;
	bool bDesyncBroadcast = false;

	// How far the peers were last logged as agreeing, to log each step once
	uint32 LoggedVerified = 0;
};
