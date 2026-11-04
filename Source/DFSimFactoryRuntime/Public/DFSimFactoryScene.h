// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "Factory/FactorySimulation.h"

// What the factory looks like, as plain data: for each layer, the transforms of the unit cubes (100 units a side,
// centered) that draw it. Building it from the simulation, a function of the state alone, is separate from putting it
// on screen so it can be tested without rendering, and drawing never touches the simulation.
namespace DFSimView
{
	enum class ELayer : uint8
	{
		Ground,
		Ore,
		Belt,
		// A small block on the belt's front half, to show which way it runs
		Arrow,
		Miner,
		Furnace,
		Chest,
		Assembler,
		OreItem,
		PlateItem,
		GearItem,
		Count
	};

	// Players are told apart by the color of a small block on their buildings; this many colors, then they repeat
	constexpr int32 MaxOwners = 8;

	struct FFactoryScene
	{
		TArray<FTransform> Layers[static_cast<int32>(ELayer::Count)];

		// For each owner (modulo MaxOwners), the marks on the buildings that player built
		TArray<FTransform> Owners[MaxOwners];

		[[nodiscard]] const TArray<FTransform>& Get(ELayer Layer) const { return Layers[static_cast<int32>(Layer)]; }
	};

	// Where the middle of a tile is: columns run along X and rows along Y, so the grid reads as the simulation's
	[[nodiscard]] inline FVector TileCenter(int32 X, int32 Y, float TileSize, float Height = 0.0f)
	{
		return FVector((X + 0.5f) * TileSize, (Y + 0.5f) * TileSize, Height);
	}

	// Which way a building faces, as a step on the grid: East is +X, North is up the screen (-Y)
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FVector2D Facing(uint8 Direction);

	DFSIMFACTORYRUNTIME_API void BuildFactoryScene(const DFSim::FFactorySimulation& Sim, float TileSize, FFactoryScene& Out);
} // namespace DFSimView
