// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "DFSimBakeTerrainCommandlet.h"

#include "DFSimTerrainSettings.generated.h"

// What the terrain tools of the editor (create a Landscape, check it, bake it) share about the map, in Project Settings under Plugins, DFSim Terrain. They are the
// parameters of the bake (see UDFSimBakeTerrainCommandlet), so a Landscape made and checked with them is one the bake accepts.
UCLASS(Config = Game, DefaultConfig, DisplayName = "DFSim Terrain")
class UDFSimTerrainSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UDFSimTerrainSettings() { CategoryName = TEXT("Plugins"); }

	// The bake of these settings, with its layers
	DFSimBakeTerrain::FRequest ToRequest() const
	{
		DFSimBakeTerrain::FRequest Request;
		Request.Settings.Width = Width;
		Request.Settings.Depth = Depth;
		Request.Settings.ZeroLevel = ZeroLevel;
		Request.Settings.Tolerance = Tolerance;
		Request.OriginX = static_cast<float>(Origin.X);
		Request.OriginY = static_cast<float>(Origin.Y);
		Request.CellSize = CellSize;
		Request.BlockedLayer = BlockedLayer;
		Request.OreLayer = OreLayer;
		return Request;
	}

	// The size of the map in cells (the prototype's simulation is 32 by 32)
	UPROPERTY(Config, EditAnywhere, Category = "Map", meta = (ClampMin = "1", ClampMax = "32"))
	int32 Width = 32;

	UPROPERTY(Config, EditAnywhere, Category = "Map", meta = (ClampMin = "1", ClampMax = "32"))
	int32 Depth = 32;

	// Where the corner of the cell at column 0, row 0 is, in world units
	UPROPERTY(Config, EditAnywhere, Category = "Map")
	FVector2D Origin = FVector2D::ZeroVector;

	// The side of a cell in world units (100: a meter)
	UPROPERTY(Config, EditAnywhere, Category = "Map", meta = (ClampMin = "1"))
	float CellSize = 100.0f;

	// The height in meters that is the world's level 0 (a new Landscape is flat at it)
	UPROPERTY(Config, EditAnywhere, Category = "Map")
	float ZeroLevel = 0.0f;

	// How far a height may be from a whole number of meters before the bake refuses it
	UPROPERTY(Config, EditAnywhere, Category = "Map", meta = (ClampMin = "0"))
	float Tolerance = 0.05f;

	// The paint layers that mark the cells that cannot be built on and the cells that have ore
	UPROPERTY(Config, EditAnywhere, Category = "Layers")
	FString BlockedLayer = TEXT("Blocked");

	UPROPERTY(Config, EditAnywhere, Category = "Layers")
	FString OreLayer = TEXT("Ore");

	// The terrain asset the Bake Terrain tool writes (a new bake of the map is written over it)
	UPROPERTY(Config, EditAnywhere, Category = "Bake", meta = (LongPackageName))
	FString TerrainAsset = TEXT("/Game/Factory/DA_FactoryTerrain");

	// Where the layer infos of a new Landscape are saved
	UPROPERTY(Config, EditAnywhere, Category = "Layers", meta = (LongPackageName))
	FDirectoryPath LayerFolder = FDirectoryPath{TEXT("/Game/Factory/Layers")};
};
