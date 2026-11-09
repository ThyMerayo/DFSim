// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimFactoryInput.h"

namespace DFSimView
{
	bool RayToGround(const FVector& Origin, const FVector& Direction, FVector& OutPoint)
	{
		if (FMath::Abs(Direction.Z) < UE_KINDA_SMALL_NUMBER)
		{
			return false;
		}
		OutPoint = FMath::RayPlaneIntersection(Origin, Direction, FPlane(FVector::ZeroVector, FVector::UpVector));
		// Behind the origin is no hit
		return FVector::DotProduct(OutPoint - Origin, Direction) >= 0.0;
	}

	bool TileAt(const FVector& Point, float TileSize, int32& OutX, int32& OutY)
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

	bool AimTile(const FVector& Eye, const FVector& Direction, float TileSize, float Reach, int32& OutX, int32& OutY)
	{
		FVector Ground;
		return RayToGround(Eye, Direction, Ground) && FVector::Dist(Eye, Ground) <= Reach && TileAt(Ground, TileSize, OutX, OutY);
	}

	FVector2D Walked(const FVector2D& From, float Yaw, float Forward, float Right, float Speed, float DeltaSeconds, float TileSize)
	{
		FVector2D Wish(Forward, Right);
		if (Wish.SizeSquared() > 1.0)
		{
			Wish.Normalize();
		}
		const double Turn = FMath::DegreesToRadians(Yaw);
		const FVector2D Ahead(FMath::Cos(Turn), FMath::Sin(Turn));
		const FVector2D Aside(-Ahead.Y, Ahead.X);
		const FVector2D To = From + (Ahead * Wish.X + Aside * Wish.Y) * (Speed * DeltaSeconds);
		return FVector2D(
			FMath::Clamp(To.X, 0.0, static_cast<double>(DFSim::FFactorySimulation::Width) * TileSize), FMath::Clamp(To.Y, 0.0, static_cast<double>(DFSim::FFactorySimulation::Height) * TileSize));
	}

	float ClampedPitch(float Pitch)
	{
		return FMath::Clamp(Pitch, -89.0f, 89.0f);
	}

	DFSim::EDirection Rotated(DFSim::EDirection Direction)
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

	DFSim::FCommand PlaceCommand(int32 X, int32 Y, DFSim::EBuilding Building, DFSim::EDirection Direction)
	{
		DFSim::FCommand Command;
		Command.Type = static_cast<uint16>(DFSim::EFactoryCommand::Place);
		Command.Args[0] = X;
		Command.Args[1] = Y;
		Command.Args[2] = static_cast<int32>(Building);
		Command.Args[3] = static_cast<int32>(Direction);
		return Command;
	}

	DFSim::FCommand RemoveCommand(int32 X, int32 Y)
	{
		DFSim::FCommand Command;
		Command.Type = static_cast<uint16>(DFSim::EFactoryCommand::Remove);
		Command.Args[0] = X;
		Command.Args[1] = Y;
		return Command;
	}

	void TileCorners(int32 X, int32 Y, float TileSize, FVector (&Out)[4], float Height)
	{
		Out[0] = FVector(X * TileSize, Y * TileSize, Height);
		Out[1] = FVector((X + 1) * TileSize, Y * TileSize, Height);
		Out[2] = FVector((X + 1) * TileSize, (Y + 1) * TileSize, Height);
		Out[3] = FVector(X * TileSize, (Y + 1) * TileSize, Height);
	}

	void FacingLine(int32 X, int32 Y, DFSim::EDirection Direction, float TileSize, FVector& OutFrom, FVector& OutTo, float Height)
	{
		const FVector2D Step = Facing(static_cast<uint8>(Direction));
		OutFrom = TileCenter(X, Y, TileSize, Height);
		OutTo = OutFrom + FVector(Step.X * 0.4f * TileSize, Step.Y * 0.4f * TileSize, 0.0f);
	}
} // namespace DFSimView
