// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "DFSimRelay.h"
#include "Snapshot/LateJoinBundle.h"

namespace DFSim
{
	class ISimulation;
} // namespace DFSim

// What the host sends a player who has just taken a seat of a game in progress: its simulation as it stands, between
// ticks, and what the relay has passed on for that tick and later. Seat must already be taken in the relay, so that the
// bundle says it is played, and the relay must have sent the empty seats' input up to the host's last issued tick.
DFSIMRUNTIME_API DFSim::FLateJoinBundle MakeLateJoinBundle(const FDFSimRelay& Relay, const DFSim::ISimulation& HostSimulation, uint32 SimVersion, uint16 Seat);
