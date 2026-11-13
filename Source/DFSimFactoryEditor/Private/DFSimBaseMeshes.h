// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UStaticMesh;
class UMaterialInterface;

// The art of the base game: a simple low-poly static mesh for each of its structures, made in code so that it needs no modelling tool and is the same every
// time. A mesh is made to the size of a tile, the way the view expects: 100 units across, with its middle at the origin, its floor at 0 and its front towards
// +X, which is the way a structure faces. The colors are vertex colors, and every mesh uses the one material that shows them.
namespace DFSimBaseMeshes
{
	// Makes a material that shows the vertex colors as the base color
	void SetUpMaterial(UMaterial& Material);

	// Fills a static mesh with the shape of a base structure, by its permanent id (1 to 5: belt, miner, furnace, chest, assembler), and gives it the material.
	// False when there is no such structure
	[[nodiscard]] bool SetUpMesh(UStaticMesh& Mesh, int32 StructureId, UMaterialInterface* Material);

	// The mesh of the sample mod's floor, a block a whole level tall with a lighter plate on top, so that what stands on it stands on the top of its box
	[[nodiscard]] bool SetUpFloorMesh(UStaticMesh& Mesh, UMaterialInterface* Material);

	// The mesh of the sample mod's inclines: a wedge for a box two cells long and two levels tall that the belt rises or, descending, falls along by one level
	[[nodiscard]] bool SetUpInclineMesh(UStaticMesh& Mesh, UMaterialInterface* Material, bool bDescending);

	// The mesh of the sample mod's foundry, in the same style and with the same material
	[[nodiscard]] bool SetUpFoundryMesh(UStaticMesh& Mesh, UMaterialInterface* Material);
} // namespace DFSimBaseMeshes
