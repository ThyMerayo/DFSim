// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimFactoryBot.h"

namespace DFSimView
{
	DFSim::FCommand BotCommand(const DFSim::FFactorySimulation& Sim, FRandomStream& Random)
	{
		using namespace DFSim;

		TArray<int32> Buildings;
		TArray<int32> FreeOre;
		for (int32 Index = 0; Index < FFactorySimulation::TileCount; ++Index)
		{
			const FTile& Tile = Sim.GetTile(Index % FFactorySimulation::Width, Index / FFactorySimulation::Width);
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
			return RemoveCommand(Index % FFactorySimulation::Width, Index / FFactorySimulation::Width);
		}
		if (!FreeOre.IsEmpty() && (Buildings.IsEmpty() || Random.FRand() < 0.3f))
		{
			const int32 Index = FreeOre[Random.RandRange(0, FreeOre.Num() - 1)];
			return PlaceCommand(Index % FFactorySimulation::Width, Index / FFactorySimulation::Width, EBuilding::Miner, AnyWay());
		}
		if (!Buildings.IsEmpty())
		{
			// The tile ahead of a building, with a belt to carry on, or sometimes the end of the line
			const int32 Index = Buildings[Random.RandRange(0, Buildings.Num() - 1)];
			const FTile& From = Sim.GetTile(Index % FFactorySimulation::Width, Index / FFactorySimulation::Width);
			const FVector2D Step = Facing(From.Direction);
			const int32 X = Index % FFactorySimulation::Width + FMath::RoundToInt(Step.X);
			const int32 Y = Index / FFactorySimulation::Width + FMath::RoundToInt(Step.Y);
			const float Pick = Random.FRand();
			const EBuilding Building = Pick < 0.7f ? EBuilding::Belt : (Pick < 0.82f ? EBuilding::Furnace : (Pick < 0.9f ? EBuilding::Assembler : EBuilding::Chest));
			// Mostly straight on, sometimes a turn
			const EDirection Way = Random.FRand() < 0.8f ? static_cast<EDirection>(From.Direction) : AnyWay();
			return PlaceCommand(X, Y, Building, Way);
		}
		// Nothing to build on: ask for something the simulation refuses, which is still a command
		return RemoveCommand(Random.RandRange(0, FFactorySimulation::Width - 1), Random.RandRange(0, FFactorySimulation::Height - 1));
	}
} // namespace DFSimView
