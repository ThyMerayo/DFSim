// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "DFSimBakeTerrainCommandlet.h"

class ALandscape;
class UWorld;

// The tools for making the Landscape of a map in the editor so that the bake takes it (see UDFSimBakeTerrainCommandlet). They work on a world, so that they can be
// tested on one made in memory, and the menus of the editor call them on the open map with the values of UDFSimTerrainSettings.
namespace DFSimLandscapeTools
{
	struct FCreateRequest
	{
		// The map, as in the bake
		int32 Width = 32;
		int32 Depth = 32;
		float OriginX = 0.0f;
		float OriginY = 0.0f;
		float CellSize = 100.0f;
		float ZeroLevel = 0.0f;
		// The paint layers to add, empty for none
		FString BlockedLayer = TEXT("Blocked");
		FString OreLayer = TEXT("Ore");
		// Where the layer infos are saved as assets, empty to keep them in memory (a test)
		FString LayerFolder;
	};

	// The quads on a side of a Landscape component here (one section of 63, a size the engine allows)
	constexpr int32 ComponentQuads = 63;

	// Makes a Landscape in the world that covers the map: a quad is a cell, so a lattice point is a vertex, it starts at the origin of the map, it is flat at the zero
	// level, and a step of its heightmap is a 128th of a meter, so a sculpted hill can be put on whole meters. It has the two paint layers, which do not blend with each
	// other, so ore can be painted on blocked ground. Null, with the reason, when the world already has a Landscape or the request cannot make one.
	[[nodiscard]] ALandscape* CreateLandscape(UWorld& World, const FCreateRequest& Request, FString& OutError);

	// Every point of the map's lattice that the bake would refuse for its height (not on the Landscape, not a whole number of levels within the tolerance, under level 0,
	// at the build height), in the order of the rows. The layers of the request are not used. False, with the reason, when the world has no Landscape.
	[[nodiscard]] bool CheckHeights(UWorld& World, const DFSimBakeTerrain::FRequest& Request, TArray<DFSimTerrain::FHeightProblem>& OutProblems, FString& OutError);

	// Moves the heightmap of the Landscape at every point CheckHeights finds, except those with no height, to the nearest whole level (kept from level 0 to the build
	// height), and gives the number of points moved. It touches nothing, and says why, when a point to move is not on a vertex of the Landscape (the cell is not a
	// quad, or the origin is off the grid) or when the map runs off the Landscape.
	[[nodiscard]] bool SnapHeights(UWorld& World, const DFSimBakeTerrain::FRequest& Request, int32& OutMoved, FString& OutError);
} // namespace DFSimLandscapeTools
