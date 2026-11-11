// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "Commandlets/Commandlet.h"
#include "CoreMinimal.h"

#include "DFSimBakeTerrainCommandlet.generated.h"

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
