// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "Factory/FactorySimulation.h"

namespace DFSimView
{
	// A placement the local player has sent and the simulation has not run yet: a click is only a command in the queue, which runs on every peer ExecuteTick, a few
	// ticks later
	struct FPendingPlacement
	{
		int32 X = 0;
		int32 Y = 0;
		int32 Level = 0;
		// The runtime index of the kind
		uint32 Kind = 0;
		DFSim::EDirection Direction = DFSim::EDirection::East;
		// The tick that runs the command: while the simulation has not run past it, what was clicked is not there yet
		uint32 ExecuteTick = 0;
	};

	// The placements still on their way, kept so that the view can show each where it was clicked until the structure stands or the command is refused (the
	// simulation's answer is what is drawn from then on, built or not). Local to the view: nothing of it is simulated, saved or sent.
	class DFSIMFACTORYRUNTIME_API FPendingPlacements
	{
	public:
		// The most placements kept: past it the oldest is forgotten, since a player does not have more in flight than a few ticks of clicks
		static constexpr int32 MaxPending = 64;

		void Add(const FPendingPlacement& Placement);

		// Forgets every placement whose tick the simulation, now at SimTick (the next tick to run), has run: it is built, or it was refused, and the world shows which
		void Settle(uint32 SimTick);

		void Reset() { Placements.Reset(); }

		[[nodiscard]] const TArray<FPendingPlacement>& Get() const { return Placements; }

	private:
		TArray<FPendingPlacement> Placements;
	};
} // namespace DFSimView
