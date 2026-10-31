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
	[[nodiscard]] inline bool RayToGround(const FVector& Origin, const FVector& Direction, FVector& OutPoint)
	{
		if (FMath::Abs(Direction.Z) < UE_KINDA_SMALL_NUMBER)
		{
			return false;
		}
		OutPoint = FMath::RayPlaneIntersection(Origin, Direction, FPlane(FVector::ZeroVector, FVector::UpVector));
		// Behind the origin is no hit
		return FVector::DotProduct(OutPoint - Origin, Direction) >= 0.0;
	}

	// The tile a point on the ground is over, or false outside the grid
	[[nodiscard]] inline bool TileAt(const FVector& Point, float TileSize, int32& OutX, int32& OutY)
	{
		const double X = FMath::FloorToDouble(Point.X / TileSize);
		const double Y = FMath::FloorToDouble(Point.Y / TileSize);
		if (X < 0.0 || Y < 0.0 || X >= DFSim::FFactorySimulation::Width || Y >= DFSim::FFactorySimulation::Height)
		{
			return false;
		}
		OutX = static_cast<int32>(X);
		OutY = static_cast<int32>(Y);
		return true;
	}

	// A quarter turn clockwise as seen on the screen, where North is up: east, south, west, north
	[[nodiscard]] inline DFSim::EDirection Rotated(DFSim::EDirection Direction)
	{
		switch (Direction)
		{
			case DFSim::EDirection::East:
				return DFSim::EDirection::South;
			case DFSim::EDirection::South:
				return DFSim::EDirection::West;
			case DFSim::EDirection::West:
				return DFSim::EDirection::North;
			default:
				return DFSim::EDirection::East;
		}
	}

	[[nodiscard]] inline DFSim::FCommand PlaceCommand(int32 X, int32 Y, DFSim::EBuilding Building, DFSim::EDirection Direction)
	{
		DFSim::FCommand Command;
		Command.Type = static_cast<uint16>(DFSim::EFactoryCommand::Place);
		Command.Args[0] = X;
		Command.Args[1] = Y;
		Command.Args[2] = static_cast<int32>(Building);
		Command.Args[3] = static_cast<int32>(Direction);
		return Command;
	}

	[[nodiscard]] inline DFSim::FCommand RemoveCommand(int32 X, int32 Y)
	{
		DFSim::FCommand Command;
		Command.Type = static_cast<uint16>(DFSim::EFactoryCommand::Remove);
		Command.Args[0] = X;
		Command.Args[1] = Y;
		return Command;
	}

	// The corners of a tile on the ground, going round it: top left, top right, bottom right, bottom left on the screen
	inline void TileCorners(int32 X, int32 Y, float TileSize, FVector (&Out)[4], float Height = 0.0f)
	{
		Out[0] = FVector(X * TileSize, Y * TileSize, Height);
		Out[1] = FVector((X + 1) * TileSize, Y * TileSize, Height);
		Out[2] = FVector((X + 1) * TileSize, (Y + 1) * TileSize, Height);
		Out[3] = FVector(X * TileSize, (Y + 1) * TileSize, Height);
	}

	// The line from the middle of a tile to a point near its edge on the side a building there would face
	inline void FacingLine(int32 X, int32 Y, DFSim::EDirection Direction, float TileSize, FVector& OutFrom, FVector& OutTo, float Height = 0.0f)
	{
		const FVector2D Step = Facing(static_cast<uint8>(Direction));
		OutFrom = TileCenter(X, Y, TileSize, Height);
		OutTo = OutFrom + FVector(Step.X * 0.4f * TileSize, Step.Y * 0.4f * TileSize, 0.0f);
	}
} // namespace DFSimView
