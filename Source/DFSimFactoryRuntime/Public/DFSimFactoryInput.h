// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "DFSimFactoryScene.h"
#include "Replay/Command.h"

// What the player's mouse and keys mean to the factory, as plain functions: which tile a point on the screen is over, what
// to ask the simulation for, and where the cursor goes. Like the scene they are separate from the actor that reads
// the devices, so they can be tested without a window, and they never touch the simulation: a click only becomes a command
// to queue, which every peer then runs in the agreed order.
namespace DFSimView
{
	// Where a ray from the camera meets the ground plane at zero. An orthographic camera's rays all point straight down, a
	// perspective one's fan out; both come out the same here
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool RayToGround(const FVector& Origin, const FVector& Direction, FVector& OutPoint);

	// The tile a point on the ground is over, or false outside the grid
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool TileAt(const FVector& Point, float TileSize, int32& OutX, int32& OutY);

	// A quarter turn clockwise as seen on the screen, where North is up: east, south, west, north
	[[nodiscard]] DFSIMFACTORYRUNTIME_API DFSim::EDirection Rotated(DFSim::EDirection Direction);

	[[nodiscard]] DFSIMFACTORYRUNTIME_API DFSim::FCommand PlaceCommand(int32 X, int32 Y, DFSim::EBuilding Building, DFSim::EDirection Direction);

	[[nodiscard]] DFSIMFACTORYRUNTIME_API DFSim::FCommand RemoveCommand(int32 X, int32 Y);

	// The corners of a tile on the ground, going round it: top left, top right, bottom right, bottom left on the screen
	DFSIMFACTORYRUNTIME_API void TileCorners(int32 X, int32 Y, float TileSize, FVector (&Out)[4], float Height = 0.0f);

	// The line from the middle of a tile to a point near its edge on the side a building there would face
	DFSIMFACTORYRUNTIME_API void FacingLine(int32 X, int32 Y, DFSim::EDirection Direction, float TileSize, FVector& OutFrom, FVector& OutTo, float Height = 0.0f);
} // namespace DFSimView
