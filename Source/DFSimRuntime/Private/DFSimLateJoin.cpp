// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimLateJoin.h"

#include "Lockstep/Simulation.h"
#include "Snapshot/Snapshot.h"

DFSim::FLateJoinBundle MakeLateJoinBundle(const FDFSimRelay& Relay, const DFSim::ISimulation& HostSimulation, uint32 SimVersion, uint16 Seat)
{
	DFSim::FLateJoinBundle Bundle;
	Bundle.Player = Seat;
	Bundle.NextIssue = Relay.GetNextExpected(Seat);
	Bundle.Snapshot = DFSim::FSnapshot::Capture(HostSimulation, SimVersion);
	for (int32 Index = 0; Index < Relay.NumSeats(); ++Index)
	{
		Bundle.Active.Add(Relay.IsOccupied(static_cast<uint16>(Index)) ? 1 : 0);
	}

	TArray<FRelayedMessage> Logged;
	Relay.CollectLog(Bundle.Snapshot.Tick, Logged);
	for (FRelayedMessage& Message : Logged)
	{
		DFSim::FLateJoinBundle::FMessage Entry;
		Entry.From = Message.From;
		Entry.Bytes = MoveTemp(Message.Bytes);
		Bundle.Messages.Add(MoveTemp(Entry));
	}
	return Bundle;
}
