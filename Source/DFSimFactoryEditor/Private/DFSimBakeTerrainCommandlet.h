// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "Commandlets/Commandlet.h"
#include "CoreMinimal.h"

#include "DFSimTerrainAsset.h"

#include "DFSimBakeTerrainCommandlet.generated.h"

class ALandscapeProxy;
class FLoaderAdapterShape;
class UDFSimTerrainAsset;
class UWorld;

// The bake of a world's Landscape, apart from loading a map (the commandlet below does that), so that it can be tested on a world made in memory
namespace DFSimBakeTerrain
{
	struct FRequest
	{
		DFSimTerrain::FBakeSettings Settings;
		float OriginX = 0.0f;
		float OriginY = 0.0f;
		float CellSize = 100.0f;
		// The names of the paint layers that mark blocked cells and ore, empty for none
		FString BlockedLayer;
		FString OreLayer;
		// Whether to have the Landscape's edit layers composed into its heightmap before it is read: what is sculpted on several layers is only in the heightmap once the
		// editor has rendered them. The tools on demand want it; the preview, which reads twice a second in an editor that renders them itself, does not.
		bool bComposeLayers = true;
	};

	// Keeps the part of a World Partition world that the map covers loaded (a margin of two cells around it), for as long as it lives: the Landscape of such a world
	// comes in pieces that are not there until they are asked for. In a world that is not partitioned it does nothing.
	class FMapLoader
	{
	public:
		FMapLoader(UWorld& World, const FRequest& Request);
		~FMapLoader();
		FMapLoader(const FMapLoader&) = delete;
		FMapLoader& operator=(const FMapLoader&) = delete;

		// Whether the world is partitioned and its map is held loaded
		[[nodiscard]] bool IsLoading() const { return Shape.IsValid(); }

	private:
		TUniquePtr<FLoaderAdapterShape> Shape;
	};

	// The first Landscape of the world, or null
	[[nodiscard]] ALandscapeProxy* FindLandscape(UWorld& World);

	// Where the lattice point X, Y of the map is in the quads of the Landscape (a whole number where the point is on a vertex)
	[[nodiscard]] FVector2D LatticeToQuad(const ALandscapeProxy& Landscape, const FRequest& Request, int32 X, int32 Y);

	// The sampler the bake reads the first Landscape of the world through (heights from its edit data, layers from its paint). It holds the heights as they are now, so
	// it is made again after the Landscape is edited. False, with the reason, when there is no Landscape or a layer is missing.
	[[nodiscard]] bool MakeSampler(UWorld& World, const FRequest& Request, DFSimTerrain::FBakeSampler& OutSampler, FString& OutError);

	// Bakes the terrain of the first Landscape of the world, with the heights read from its edit data. False, with the reason, when there is none or the bake is refused
	[[nodiscard]] bool BakeWorld(UWorld& World, const FRequest& Request, DFSim::FTerrain& OutTerrain, FString& OutError);

	// Bakes the world's terrain into the terrain asset of that package (made if it is not there, and written over if it is: a new bake of a map is the same asset), and
	// leaves saving it to the caller. Nothing is made or changed when the bake is refused. False, with the reason, when the package name is not one or the bake fails.
	[[nodiscard]] bool BakeToAsset(UWorld& World, const FRequest& Request, const FString& PackageName, UDFSimTerrainAsset*& OutAsset, FString& OutError);
} // namespace DFSimBakeTerrain

// Bakes the terrain of a map from its Landscape into a terrain asset (see UDFSimTerrainAsset): the heights of the points of the lattice the cells sit on, the cells
// that are blocked and the cells that have ore, each from a paint layer of the Landscape.
//
//   UnrealEditor-Cmd.exe <project> -run=DFSimBakeTerrain -Map=/Game/Maps/Factory -Out=/Game/Factory/DA_FactoryTerrain
//       [-Width=32 -Depth=32] [-OriginX=0 -OriginY=0] [-CellSize=100] [-Zero=0] [-Tolerance=0.05]
//       [-BlockedLayer=Blocked] [-OreLayer=Ore]
//
// The cell at column 0, row 0 has its corner at (OriginX, OriginY) in world units, and a cell is CellSize units (100: a meter) on a side, so the lattice point X, Y
// is at OriginX + X * CellSize, OriginY + Y * CellSize. Heights are read in meters (world units are centimeters), counted from Zero, and must be whole meters within
// the tolerance: the Landscape has to be authored on whole-meter heights, since rounding a free-form one would leave a structure off the ground it is drawn on.
// A layer that is not named is not used, and one that is named and not on the Landscape is an error. It exits with 1 when the bake is refused, with the reason.
UCLASS()
class UDFSimBakeTerrainCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
