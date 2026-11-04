// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

#include "DFSimFactoryInput.h"

// A player that plays by itself, for trying a game with several peers without several people: from what the factory looks like now it
// chooses a command, the way a player's click would. It only reads the simulation, and its randomness is its own (a stream the caller
// owns), never the simulation's, so what it chooses can differ between peers without anything diverging: the commands it returns go
// through the lockstep layer like anybody's.
namespace DFSimView
{
	// Mostly starts miners on free ore and extends what is there with belts, furnaces and chests ahead of a building, now and then takes a
	// building down. Some of the commands are refused (somebody else got there first, a miner needs ore); that is part of the test.
	[[nodiscard]] DFSIMFACTORYRUNTIME_API DFSim::FCommand BotCommand(const DFSim::FFactorySimulation& Sim, FRandomStream& Random);
} // namespace DFSimView
