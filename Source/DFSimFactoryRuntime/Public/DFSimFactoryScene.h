// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "Factory/FactorySimulation.h"

// What the factory looks like, as plain data: the transforms of what draws it, for the terrain, for each kind of structure, for each kind of item and for the
// marks of the players. Building it from the simulation, a function of the state alone, is separate from putting it on screen so it can be tested without
// rendering, and drawing never touches the simulation.
//
// Nothing here knows the base game: a structure is drawn by its kind, whatever kinds the content has. How a kind looks is a FKindLook, which the view fills in
// from the art of the kind's asset; a kind without art is drawn as a block.
namespace DFSimView
{
	// What is drawn apart from the structures and the items
	enum class ELayer : uint8
	{
		Ground,
		Ore,
		// A small block on the front half of what hands items on, to show which way it faces
		Arrow,
		// A square on top of a store that has a mesh, which grows as it fills: a mesh cannot grow as a block does
		Gauge,
		Count
	};

	// How one kind of structure is drawn. With no mesh it is a block, a box of Width of a tile, Thickness of a tile high, its middle Center percent of a tile above
	// the ground; with a mesh it is the mesh, which is made to the size of a tile (100 units) and placed at the middle of the tile on the ground, turned to face the
	// way the structure faces. Top is how high it reaches, in percent of a tile, which is where the arrow and the items go.
	//
	// A structure that fills a box of several cells is drawn once, over the whole box: the footprint of the block or the mesh is stretched to the box (a mesh to
	// the kind's width and depth along and across the way it faces) and its height to the kind's height in cells, Width and Thickness being the share of a cell
	// as for one cell. A mesh of a large kind is therefore made to the size of the box, not of a tile.
	struct FKindLook
	{
		bool bBlock = true;
		float Width = 0.9f;
		float Thickness = 0.8f;
		float Center = 40.0f;
		float Top = 80.0f;

		// A block that grows as the structure fills, full at a hundred items, which is how a store shows how much it holds
		bool bFills = false;

		// Whether it hands items on, and so has an arrow
		bool bArrow = false;

		// Whether it carries the item it holds in plain sight, as a belt does
		bool bShowsItem = false;
	};

	// The looks of the kinds of a content, one for each, indexed by the runtime index of the kind (entry 0 is for no kind). They are blocks, as they always were
	// for the base game's kinds and in a generic shape for any other; whether a kind has an arrow and shows its item follows from its machine
	[[nodiscard]] DFSIMFACTORYRUNTIME_API TArray<FKindLook> MakeKindLooks(const DFSim::FContent& Content);

	// Players are told apart by the color of a small block on their buildings; this many colors, then they repeat
	constexpr int32 MaxOwners = 8;

	struct FFactoryScene
	{
		TArray<FTransform> Layers[static_cast<int32>(ELayer::Count)];

		// For each kind of structure, by the runtime index of the kind, where each one stands (a block's transform includes its size)
		TArray<TArray<FTransform>> Kinds;

		// For each kind of item, by the runtime index of the item, the blocks that show it
		TArray<TArray<FTransform>> Items;

		// For each owner (modulo MaxOwners), the marks on the buildings that player built
		TArray<FTransform> Owners[MaxOwners];

		[[nodiscard]] const TArray<FTransform>& Get(ELayer Layer) const { return Layers[static_cast<int32>(Layer)]; }

		// Where the structures of a kind stand, empty for a number that is no kind
		[[nodiscard]] const TArray<FTransform>& GetKind(uint32 Kind) const;
		[[nodiscard]] const TArray<FTransform>& GetItem(uint32 Item) const;
	};

	// Where the middle of a tile is: columns run along X and rows along Y, so the grid reads as the simulation's
	[[nodiscard]] inline FVector TileCenter(int32 X, int32 Y, float TileSize, float Height = 0.0f)
	{
		return FVector((X + 0.5f) * TileSize, (Y + 0.5f) * TileSize, Height);
	}

	// How high the ground is at a point, in world units: a level is a tile tall, and the height between the lattice points the cells sit on is interpolated
	// bilinearly. A point off the map takes the nearest edge.
	[[nodiscard]] DFSIMFACTORYRUNTIME_API float GroundHeightAt(const DFSim::FTerrain& Terrain, float X, float Y, float TileSize);

	// Where a structure of a box stands: the lowest point of the ground under its footprint, which is the ground's level where it is flat, as a structure's footprint
	// must be
	[[nodiscard]] DFSIMFACTORYRUNTIME_API float BoxBase(const DFSim::FTerrain& Terrain, const DFSim::FCellBox& Box, float TileSize);

	// Which way a building faces, as a step on the grid: East is +X, North is up the screen (-Y)
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FVector2D Facing(uint8 Direction);

	// Where the one structure of a kind that is about to be placed is drawn (the ghost), as it would be once built: the same place, size and turn as its
	// transform in the scene, and a store drawn as a block at the height of an empty one. Box is the box it would fill (FFactorySimulation::BoxFor), so a large
	// structure's ghost covers all of its cells. Base is the height of the ground it would stand on (BoxBase).
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FTransform GhostTransform(const FKindLook& Look, const DFSim::FStructureDef& Def, const DFSim::FCellBox& Box, DFSim::EDirection Direction, float TileSize, float Base = 0.0f);

	// Builds the scene of a simulation with the given looks, one for each kind (see MakeKindLooks), or with the default looks of its content
	DFSIMFACTORYRUNTIME_API void BuildFactoryScene(const DFSim::FFactorySimulation& Sim, float TileSize, TConstArrayView<FKindLook> Looks, FFactoryScene& Out);
	DFSIMFACTORYRUNTIME_API void BuildFactoryScene(const DFSim::FFactorySimulation& Sim, float TileSize, FFactoryScene& Out);
} // namespace DFSimView
