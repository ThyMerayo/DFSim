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

	// Where a ray first meets the terrain (its heights, a level being a tile tall) within MaxDistance of Origin: marched along in steps of a quarter tile and the
	// last step refined, so a hill hides what is behind it. False when it leaves the map or the distance without meeting it.
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool RayToTerrain(const DFSim::FTerrain& Terrain, const FVector& Origin, const FVector& Direction, float TileSize, float MaxDistance, FVector& OutPoint);

	// The tile a point on the ground is over, or false outside the grid
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool TileAt(const FVector& Point, float TileSize, int32& OutX, int32& OutY);

	// The tile a ray from the eye lands on, if it lands on the grid within Reach of the eye: where the crosshair of a player standing in the factory points
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool AimTile(const FVector& Eye, const FVector& Direction, float TileSize, float Reach, int32& OutX, int32& OutY);

	// The same on terrain: the tile of the ground the ray from the eye meets within Reach, so it is the tile that is drawn under the crosshair or the mouse on a hill
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool AimTile(const DFSim::FTerrain& Terrain, const FVector& Eye, const FVector& Direction, float TileSize, float Reach, int32& OutX, int32& OutY);

	// What a ray from the eye meets that a player acts on: a cell, and the structure that is there to take down or the surface to build on
	struct FAim
	{
		// The cell the ray meets (the ground's, or the one over the structure's box where it hits it)
		int32 X = 0;
		int32 Y = 0;
		// The structure the ray meets first, when it is nearer than the ground: the corner and level that a Remove command names it by
		bool bOnStructure = false;
		int32 TargetX = 0;
		int32 TargetY = 0;
		int32 TargetLevel = 0;
		// The ray meets the top of a structure with a surface: a structure built now is placed at SurfaceLevel, on it
		bool bOnSurface = false;
		int32 SurfaceLevel = 0;
	};

	// Where a ray from the eye lands within Reach: on the ground or on a structure, whichever it meets first (the boxes of the structures are met as boxes, their
	// tops and sides, so a structure on a hill hides the ground behind it and one on a surface can be taken down and built next to). False when it meets neither.
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool AimAt(const DFSim::FFactorySimulation& Sim, const FVector& Eye, const FVector& Direction, float TileSize, float Reach, FAim& OutAim);

	// Where a player standing at From ends up after DeltaSeconds of walking at Speed units a second: Forward and Right are the keys held (-1 to 1 each), relative to
	// the way the player faces (Yaw in degrees, 0 along +X, turning toward +Y). Going two ways at once is no faster, and the grid's edge stops the player
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FVector2D Walked(const FVector2D& From, float Yaw, float Forward, float Right, float Speed, float DeltaSeconds, float TileSize);

	// The pitch of the view kept short of straight up and down, where the view would flip
	[[nodiscard]] DFSIMFACTORYRUNTIME_API float ClampedPitch(float Pitch);

	// A quarter turn clockwise as seen on the screen, where North is up: east, south, west, north
	[[nodiscard]] DFSIMFACTORYRUNTIME_API DFSim::EDirection Rotated(DFSim::EDirection Direction);

	// The level a structure placed on the ground at X, Y is at: the level of the ground under its footprint (a structure stands at the level of the ground it is on,
	// and 0 is only the ground of a flat map). Where the footprint has a step in it there is no such level and this is the lowest point of it, which the simulation
	// refuses with its reason; where it is off the map this is 0.
	[[nodiscard]] DFSIMFACTORYRUNTIME_API int32 PlacementLevel(const DFSim::FFactorySimulation& Sim, int32 X, int32 Y, int32 Kind, int32 Direction);

	// The level a click on a cell would place a structure at: the surface that is aimed at, or else the ground's level (PlacementLevel). A kind that may hang goes
	// instead at the first level above the ground, up to a box's height, where the simulation takes it: where a belt carries on from the end of an incline that is
	// above the ground, the cell it carries on at is aimed at on the ground, and the piece goes up to where it is held.
	[[nodiscard]] DFSIMFACTORYRUNTIME_API int32 PlaceLevelAt(const DFSim::FFactorySimulation& Sim, int32 X, int32 Y, int32 Kind, int32 Direction, bool bOnSurface, int32 SurfaceLevel);

	// The level of the structure the ground-level view finds on a cell: the lowest point of the ground under it
	[[nodiscard]] DFSIMFACTORYRUNTIME_API int32 GroundLevelAt(const DFSim::FTerrain& Terrain, int32 X, int32 Y);

	[[nodiscard]] DFSIMFACTORYRUNTIME_API DFSim::FCommand PlaceCommand(int32 X, int32 Y, DFSim::EBuilding Building, DFSim::EDirection Direction, int32 Level = 0);

	[[nodiscard]] DFSIMFACTORYRUNTIME_API DFSim::FCommand RemoveCommand(int32 X, int32 Y, int32 Level = 0);

	// The corners of a tile on the ground, going round it: top left, top right, bottom right, bottom left on the screen
	DFSIMFACTORYRUNTIME_API void TileCorners(int32 X, int32 Y, float TileSize, FVector (&Out)[4], float Height = 0.0f);

	// The line from the middle of a tile to a point near its edge on the side a building there would face
	DFSIMFACTORYRUNTIME_API void FacingLine(int32 X, int32 Y, DFSim::EDirection Direction, float TileSize, FVector& OutFrom, FVector& OutTo, float Height = 0.0f);
} // namespace DFSimView
