// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "DFSimFactoryScene.h"
#include "Replay/Command.h"

// What the player's mouse and keys mean to the factory, as plain functions: which tile a point on the screen is over, what
// to ask the simulation for, and what the cursor looks like. Like the scene they are separate from the actor that reads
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

	// The cursor over a tile: a frame around it and a block on the side the building would face, floating above everything
	// the scene draws
	inline void BuildCursor(int32 X, int32 Y, DFSim::EDirection Direction, float TileSize, TArray<FTransform>& Out)
	{
		Out.Reset();
		const float Unit = TileSize / 100.0f;
		const float Bar = 0.08f;
		const FVector Middle = TileCenter(X, Y, TileSize, 100.0f * Unit);
		// Two bars along X above and below the tile, two along Y to its left and right
		const float Side = 0.5f - Bar * 0.5f;
		Out.Add(FTransform(FRotator::ZeroRotator, Middle + FVector(0.0f, -Side * TileSize, 0.0f), FVector(1.0f * Unit, Bar * Unit, 0.04f * Unit)));
		Out.Add(FTransform(FRotator::ZeroRotator, Middle + FVector(0.0f, Side * TileSize, 0.0f), FVector(1.0f * Unit, Bar * Unit, 0.04f * Unit)));
		Out.Add(FTransform(FRotator::ZeroRotator, Middle + FVector(-Side * TileSize, 0.0f, 0.0f), FVector(Bar * Unit, 1.0f * Unit, 0.04f * Unit)));
		Out.Add(FTransform(FRotator::ZeroRotator, Middle + FVector(Side * TileSize, 0.0f, 0.0f), FVector(Bar * Unit, 1.0f * Unit, 0.04f * Unit)));
		const FVector2D Step = Facing(static_cast<uint8>(Direction));
		Out.Add(FTransform(FRotator::ZeroRotator, Middle + FVector(Step.X * 0.25f * TileSize, Step.Y * 0.25f * TileSize, 0.0f), FVector(0.25f * Unit, 0.25f * Unit, 0.04f * Unit)));
	}
} // namespace DFSimView
