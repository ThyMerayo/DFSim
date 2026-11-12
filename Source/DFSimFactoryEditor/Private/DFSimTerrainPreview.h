// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "DFSimBakeTerrainCommandlet.h"

// The overlay that shows in the viewport what the bake will read from the Landscape: the lattice of the map at the heights the bake gets, the cells it will make blocked
// and the cells it will give ore, and the points it would refuse. What is drawn is made apart from the drawing, from the same sampler the bake reads through, so it is
// tested without a viewport.
namespace DFSimTerrainPreview
{
	struct FLine
	{
		FVector A = FVector::ZeroVector;
		FVector B = FVector::ZeroVector;
		FColor Color = FColor::White;
		float Thickness = 0.0f;
	};

	struct FMarker
	{
		FVector Location = FVector::ZeroVector;
		FColor Color = FColor::White;
		float Size = 0.0f;
	};

	struct FPreview
	{
		TArray<FLine> Lines;
		TArray<FMarker> Markers;
		// How many points the bake would refuse, and how many cells are blocked and have ore, for the summary
		int32 Problems = 0;
		int32 Blocked = 0;
		int32 Ore = 0;
	};

	// The colors, so that a test and the legend in the docs can name them
	const FColor GoodColor(60, 200, 90);
	const FColor ProblemColor(255, 140, 0);
	const FColor BlockedColor(230, 50, 50);
	const FColor OreColor(250, 220, 40);

	// Makes the overlay of a map from what a sampler says. Lines join neighboring lattice points at their heights in world units (green when both are right, orange when
	// either is not, the border thicker), a red marker is on each point the bake would refuse (a purple one where there is no height, at the zero level), the cells
	// that are blocked have a red cross and the cells that have ore a yellow diamond.
	void Build(const DFSimBakeTerrain::FRequest& Request, const DFSimTerrain::FBakeSampler& Sampler, FPreview& OutPreview);

	// A line of text for the log that says what the overlay shows
	FString Summarize(const FPreview& Preview, const DFSimBakeTerrain::FRequest& Request);

	// The overlay in the viewports of the editor: on, it is made again from the open map's Landscape twice a second, so what is sculpted and painted shows as it is done
	void SetOn(bool bOn);
	bool IsOn();
} // namespace DFSimTerrainPreview
