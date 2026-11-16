// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimPendingPlacements.h"

namespace DFSimView
{
	void FPendingPlacements::Add(const FPendingPlacement& Placement)
	{
		if (Placements.Num() >= MaxPending)
		{
			Placements.RemoveAt(0);
		}
		Placements.Add(Placement);
	}

	void FPendingPlacements::Settle(uint32 SimTick)
	{
		// The command of tick T runs in the step that takes the simulation from T to T + 1, so from SimTick > T on it has run
		Placements.RemoveAll([SimTick](const FPendingPlacement& Placement) { return SimTick > Placement.ExecuteTick; });
	}
} // namespace DFSimView
