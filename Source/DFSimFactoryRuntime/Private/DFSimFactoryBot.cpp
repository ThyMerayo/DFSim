// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimFactoryBot.h"

#include "DFSimFactoryInput.h"

namespace DFSimView
{
	DFSim::FCommand BotCommand(const DFSim::FFactorySimulation& Sim, FRandomStream& Random)
	{
		using namespace DFSim;

		// What stands on a cell is what stands at the level of its ground, which is 0 only on flat ground at the bottom
		const FTerrain& Terrain = Sim.GetTerrain();
		const auto TileOf = [&](int32 Index) { return Sim.GetTile(Index % FFactorySimulation::Width, Index / FFactorySimulation::Width, GroundLevelAt(Terrain, Index % FFactorySimulation::Width, Index / FFactorySimulation::Width)); };
		const auto PlaceOf = [&](int32 X, int32 Y, EBuilding Building, EDirection Way) {
			return PlaceCommand(X, Y, Building, Way, PlacementLevel(Sim, X, Y, static_cast<int32>(Building), static_cast<int32>(Way)));
		};
		const auto RemoveOf = [&](int32 X, int32 Y) { return RemoveCommand(X, Y, GroundLevelAt(Terrain, FMath::Clamp(X, 0, Terrain.Width - 1), FMath::Clamp(Y, 0, Terrain.Depth - 1))); };

		TArray<int32> Buildings;
		TArray<int32> FreeOre;
		for (int32 Index = 0; Index < FFactorySimulation::TileCount; ++Index)
		{
			const FTile Tile = TileOf(Index);
			if (Tile.Building != static_cast<KindIndex>(EBuilding::None))
			{
				Buildings.Add(Index);
			}
			else if (Tile.Ore != 0)
			{
				FreeOre.Add(Index);
			}
		}
		const auto AnyWay = [&Random]() { return static_cast<EDirection>(Random.RandRange(0, static_cast<int32>(EDirection::Count) - 1)); };

		if (!Buildings.IsEmpty() && Random.FRand() < 0.06f)
		{
			const int32 Index = Buildings[Random.RandRange(0, Buildings.Num() - 1)];
			return RemoveOf(Index % FFactorySimulation::Width, Index / FFactorySimulation::Width);
		}
		if (!FreeOre.IsEmpty() && (Buildings.IsEmpty() || Random.FRand() < 0.3f))
		{
			const int32 Index = FreeOre[Random.RandRange(0, FreeOre.Num() - 1)];
			return PlaceOf(Index % FFactorySimulation::Width, Index / FFactorySimulation::Width, EBuilding::Miner, AnyWay());
		}
		if (!Buildings.IsEmpty())
		{
			// The tile ahead of a building, with a belt to carry on, or sometimes the end of the line
			const int32 Index = Buildings[Random.RandRange(0, Buildings.Num() - 1)];
			const FTile From = TileOf(Index);
			const FVector2D Step = Facing(From.Direction);
			const int32 X = Index % FFactorySimulation::Width + FMath::RoundToInt(Step.X);
			const int32 Y = Index / FFactorySimulation::Width + FMath::RoundToInt(Step.Y);
			const float Pick = Random.FRand();
			const EBuilding Building = Pick < 0.7f ? EBuilding::Belt : (Pick < 0.82f ? EBuilding::Furnace : (Pick < 0.9f ? EBuilding::Assembler : EBuilding::Chest));
			// Mostly straight on, sometimes a turn
			const EDirection Way = Random.FRand() < 0.8f ? static_cast<EDirection>(From.Direction) : AnyWay();
			return PlaceOf(X, Y, Building, Way);
		}
		// Nothing to build on: ask for something the simulation refuses, which is still a command
		return RemoveOf(Random.RandRange(0, FFactorySimulation::Width - 1), Random.RandRange(0, FFactorySimulation::Height - 1));
	}
} // namespace DFSimView
