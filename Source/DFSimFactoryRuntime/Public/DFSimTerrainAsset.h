// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "Factory/FactoryTerrain.h"

#include "DFSimTerrainAsset.generated.h"

// The baked terrain of a map as an asset: the bytes of a DFSim::FTerrain (see FactoryTerrain.h), which the core reads and checks and which the editor's bake writes
// from the Landscape (the DFSimBakeTerrain commandlet). The simulation never sees the asset, only the terrain it holds, and a map's terrain belongs to the content:
// what changes it is a new map version.
UCLASS(NotBlueprintable)
class DFSIMFACTORYRUNTIME_API UDFSimTerrainAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	// Takes a terrain, which must be valid: its size and the hash of it are kept for the details panel
	void SetTerrain(const DFSim::FTerrain& Terrain);

	// The terrain the asset holds. False, with the reason, when the bytes are not terrain
	bool GetTerrain(DFSim::FTerrain& OutTerrain, FString& OutError) const;

	UPROPERTY(VisibleAnywhere, Category = "Terrain")
	int32 Width = 0;

	UPROPERTY(VisibleAnywhere, Category = "Terrain")
	int32 Depth = 0;

	// The hash of the terrain as the simulation computes it, in hex, so that two bakes can be told apart without reading them
	UPROPERTY(VisibleAnywhere, Category = "Terrain")
	FString Hash;

	UPROPERTY()
	TArray<uint8> Bytes;

	// The hash is a tag of the asset in the registry, so a terrain is found by it without loading the others
	static const FName HashTag;
	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;
};

// Making terrain from samples of a source, which in the editor is a Landscape: the part that does not need one, so that it is tested without one
namespace DFSimTerrain
{
	// Where the samples are asked for and what is done with them
	struct FBakeSettings
	{
		// The size of the map in cells
		int32 Width = 0;
		int32 Depth = 0;

		// The height, in the source's own unit (meters here), that is the world's level 0: the build height is measured from it
		float ZeroLevel = 0.0f;

		// How far a height may be from a whole number: the simulation's heights are whole levels and a structure must neither float nor sink, so a source that is not
		// authored on whole meters is refused, not rounded
		float Tolerance = 0.05f;

		// The weight, from 0 to 1, at and above which a cell is blocked or has ore
		float Threshold = 0.5f;
	};

	// What the source says. Height is for a point of the lattice (X from 0 to Width, Y from 0 to Depth) and has no value where the source has none. Blocked and Ore are
	// the weights of a cell (X from 0 to Width - 1) and may be left empty for none.
	struct FBakeSampler
	{
		TFunction<TOptional<float>(int32 X, int32 Y)> Height;
		TFunction<float(int32 X, int32 Y)> Blocked;
		TFunction<float(int32 X, int32 Y)> Ore;
	};

	// Bakes the terrain. False, with the first thing wrong (and where) in OutError and OutTerrain empty, when a height is missing, is not a whole number of levels within
	// the tolerance, or is under 0 or at the build height once the zero level is taken off; or when the size or the sampler is not usable.
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool Bake(const FBakeSettings& Settings, const FBakeSampler& Sampler, DFSim::FTerrain& OutTerrain, FString& OutError);

	// What is wrong with a height of the source, for the tool that checks a Landscape before it is baked
	enum class EHeightProblem : uint8
	{
		// The source has no height there
		NoHeight,
		// The height is not a whole number of levels, within the tolerance
		NotWhole,
		// The height is under level 0 once the zero level is taken off
		BelowZero,
		// The height is at or over the build height
		TooHigh,
	};

	struct FHeightProblem
	{
		int32 X = 0;
		int32 Y = 0;
		EHeightProblem Kind = EHeightProblem::NoHeight;
		// The height in meters from the zero level (unset when there is none)
		float Meters = 0.0f;
		// The level the height would be moved to to be right, the nearest whole one kept between 0 and the build height, -1 when there is no height
		int32 Level = -1;
	};

	// Every point of the lattice that Bake would refuse, in order (row by row), where Bake says only the first. Empty when the heights are all right (the layers are not
	// looked at).
	DFSIMFACTORYRUNTIME_API void CheckHeights(const FBakeSettings& Settings, const FBakeSampler& Sampler, TArray<FHeightProblem>& OutProblems);

	// The problem in words, with the point
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FString Describe(const FHeightProblem& Problem, const FBakeSettings& Settings);
} // namespace DFSimTerrain
