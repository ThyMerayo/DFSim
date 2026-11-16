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

	bool RayToTerrain(const DFSim::FTerrain& Terrain, const FVector& Origin, const FVector& Direction, float TileSize, float MaxDistance, FVector& OutPoint)
	{
		if (!Terrain.IsValid() || Direction.IsNearlyZero())
		{
			return false;
		}
		const FVector Way = Direction.GetSafeNormal();
		// The part of the ray inside the box that holds the map and its highest ground: nothing outside it can be met
		int32 Highest = 0;
		for (const int16 Height : Terrain.Heights)
		{
			Highest = FMath::Max(Highest, static_cast<int32>(Height));
		}
		const FVector Low(0.0, 0.0, 0.0);
		const FVector High(Terrain.Width * TileSize, Terrain.Depth * TileSize, Highest * TileSize);
		double Enter = 0.0;
		double Exit = MaxDistance;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (FMath::Abs(Way[Axis]) < UE_DOUBLE_SMALL_NUMBER)
			{
				if (Origin[Axis] < Low[Axis] || Origin[Axis] > High[Axis])
				{
					return false;
				}
				continue;
			}
			double A = (Low[Axis] - Origin[Axis]) / Way[Axis];
			double B = (High[Axis] - Origin[Axis]) / Way[Axis];
			if (A > B)
			{
				Swap(A, B);
			}
			Enter = FMath::Max(Enter, A);
			Exit = FMath::Min(Exit, B);
		}
		if (Enter > Exit)
		{
			return false;
		}
		const auto Below = [&](double Distance) {
			const FVector Point = Origin + Way * Distance;
			return Point.Z <= GroundHeightAt(Terrain, static_cast<float>(Point.X), static_cast<float>(Point.Y), TileSize);
		};
		const double Step = 0.25 * TileSize;
		double Before = Enter;
		if (Below(Before))
		{
			OutPoint = Origin + Way * Before;
			return true;
		}
		for (double Distance = Enter + Step;; Distance += Step)
		{
			const double At = FMath::Min(Distance, Exit);
			if (Below(At))
			{
				// Between the last step above the ground and this one below it: halve it down to a point on the surface
				double Above = Before;
				double Under = At;
				for (int32 Round = 0; Round < 24; ++Round)
				{
					const double Middle = 0.5 * (Above + Under);
					(Below(Middle) ? Under : Above) = Middle;
				}
				OutPoint = Origin + Way * Under;
				return true;
			}
			if (At >= Exit)
			{
				return false;
			}
			Before = At;
		}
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

	bool AimTile(const DFSim::FTerrain& Terrain, const FVector& Eye, const FVector& Direction, float TileSize, float Reach, int32& OutX, int32& OutY)
	{
		FVector Ground;
		return RayToTerrain(Terrain, Eye, Direction, TileSize, Reach, Ground) && TileAt(Ground, TileSize, OutX, OutY);
	}

	bool AimAt(const DFSim::FFactorySimulation& Sim, const FVector& Eye, const FVector& Direction, float TileSize, float Reach, FAim& OutAim)
	{
		using namespace DFSim;

		OutAim = FAim();
		if (Direction.IsNearlyZero())
		{
			return false;
		}
		const FVector Way = Direction.GetSafeNormal();
		double Best = Reach;
		FVector Ground = FVector::ZeroVector;
		const bool bGround = RayToTerrain(Sim.GetTerrain(), Eye, Way, TileSize, Reach, Ground);
		if (bGround)
		{
			Best = FVector::Dist(Eye, Ground);
		}

		// The nearest box the ray enters before it meets the ground, by the slabs of its three axes
		int32 HitSlot = -1;
		int32 HitAxis = -1;
		for (int32 Slot = 0; Slot < Sim.GetSlotCount(); ++Slot)
		{
			if (!Sim.IsTaken(Slot))
			{
				continue;
			}
			const FCellBox Box = Sim.GetBox(Slot);
			const FVector Low(Box.Corner.X * TileSize, Box.Corner.Y * TileSize, Box.Corner.Level * TileSize);
			const FVector High((Box.Corner.X + Box.Width) * TileSize, (Box.Corner.Y + Box.Depth) * TileSize, (Box.Corner.Level + Box.Height) * TileSize);
			double Enter = 0.0;
			double Exit = Best;
			int32 Axis = -1;
			bool bMissed = false;
			for (int32 I = 0; I < 3 && !bMissed; ++I)
			{
				if (FMath::Abs(Way[I]) < UE_DOUBLE_SMALL_NUMBER)
				{
					bMissed = Eye[I] < Low[I] || Eye[I] > High[I];
					continue;
				}
				double A = (Low[I] - Eye[I]) / Way[I];
				double B = (High[I] - Eye[I]) / Way[I];
				if (A > B)
				{
					Swap(A, B);
				}
				if (A > Enter)
				{
					Enter = A;
					Axis = I;
				}
				Exit = FMath::Min(Exit, B);
			}
			if (!bMissed && Enter <= Exit && Enter < Best && (Axis >= 0 || Enter == 0.0))
			{
				Best = Enter;
				HitSlot = Slot;
				HitAxis = Axis;
			}
		}

		if (HitSlot < 0)
		{
			if (!bGround || !TileAt(Ground, TileSize, OutAim.X, OutAim.Y))
			{
				return false;
			}
			OutAim.TargetX = OutAim.X;
			OutAim.TargetY = OutAim.Y;
			OutAim.TargetLevel = GroundLevelAt(Sim.GetTerrain(), OutAim.X, OutAim.Y);
			return true;
		}
		const FCellBox Box = Sim.GetBox(HitSlot);
		const FVector Point = Eye + Way * Best;
		OutAim.X = FMath::Clamp(FMath::FloorToInt(static_cast<float>(Point.X / TileSize)), static_cast<int32>(Box.Corner.X), Box.Corner.X + Box.Width - 1);
		OutAim.Y = FMath::Clamp(FMath::FloorToInt(static_cast<float>(Point.Y / TileSize)), static_cast<int32>(Box.Corner.Y), Box.Corner.Y + Box.Depth - 1);
		OutAim.bOnStructure = true;
		OutAim.TargetX = Box.Corner.X;
		OutAim.TargetY = Box.Corner.Y;
		OutAim.TargetLevel = Box.Corner.Level;
		const uint32 Kind = Sim.GetTile(Box.Corner.X, Box.Corner.Y, Box.Corner.Level).Building;
		OutAim.bOnSurface = HitAxis == 2 && Way.Z < 0.0 && Sim.GetContent().IsKind(Kind) && Sim.GetContent().GetDef(Kind).bSurface;
		OutAim.SurfaceLevel = Box.Corner.Level + Box.Height;
		return true;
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

	int32 PlacementLevel(const DFSim::FFactorySimulation& Sim, int32 X, int32 Y, int32 Kind, int32 Direction)
	{
		const DFSim::FCellBox Box = Sim.BoxFor(X, Y, Kind, Direction);
		const DFSim::FTerrain& Terrain = Sim.GetTerrain();
		if (Box.Corner.X < 0 || Box.Corner.Y < 0 || Box.Corner.X + Box.Width > Terrain.Width || Box.Corner.Y + Box.Depth > Terrain.Depth)
		{
			return 0;
		}
		return Terrain.LowestHeight(Box.Corner.X, Box.Corner.Y, Box.Width, Box.Depth);
	}

	int32 PlaceLevelAt(const DFSim::FFactorySimulation& Sim, int32 X, int32 Y, int32 Kind, int32 Direction, bool bOnSurface, int32 SurfaceLevel)
	{
		if (bOnSurface)
		{
			return SurfaceLevel;
		}
		const int32 Ground = PlacementLevel(Sim, X, Y, Kind, Direction);
		if (!Sim.GetContent().IsKind(static_cast<uint32>(Kind)) || !Sim.GetContent().GetDef(static_cast<uint32>(Kind)).bHanging)
		{
			return Ground;
		}
		for (int32 Level = Ground + 1; Level <= Ground + DFSim::MaxBoxHeight && Level < DFSim::MaxLevels; ++Level)
		{
			if (Sim.CheckPlace(X, Y, Kind, Direction, Level) == DFSim::EFactoryResult::Done)
			{
				return Level;
			}
		}
		return Ground;
	}

	int32 GroundLevelAt(const DFSim::FTerrain& Terrain, int32 X, int32 Y)
	{
		return Terrain.LowestHeight(X, Y, 1, 1);
	}

	DFSim::FCommand PlaceCommand(int32 X, int32 Y, DFSim::EBuilding Building, DFSim::EDirection Direction, int32 Level)
	{
		DFSim::FCommand Command;
		Command.Type = static_cast<uint16>(DFSim::EFactoryCommand::Place);
		Command.Args[0] = X;
		Command.Args[1] = Y;
		Command.Args[2] = static_cast<int32>(Building);
		Command.Args[3] = static_cast<int32>(Direction) + 256 * Level;
		return Command;
	}

	DFSim::FCommand RemoveCommand(int32 X, int32 Y, int32 Level)
	{
		DFSim::FCommand Command;
		Command.Type = static_cast<uint16>(DFSim::EFactoryCommand::Remove);
		Command.Args[0] = X;
		Command.Args[1] = Y;
		Command.Args[2] = Level;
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
