// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimTerrainAsset.h"

#include "Factory/FactoryUnits.h"
#include "Replay/ByteStream.h"

const FName UDFSimTerrainAsset::HashTag(TEXT("DFSimTerrainHash"));

void UDFSimTerrainAsset::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);
	Context.AddTag(UObject::FAssetRegistryTag(HashTag, Hash, UObject::FAssetRegistryTag::TT_Hidden));
}

void UDFSimTerrainAsset::SetTerrain(const DFSim::FTerrain& Terrain)
{
	DFSim::FByteWriter Writer;
	Terrain.Save(Writer);
	Bytes = MoveTemp(Writer.Bytes);
	Width = Terrain.Width;
	Depth = Terrain.Depth;
	Hash = FString::Printf(TEXT("%016llx"), Terrain.Hash());
}

bool UDFSimTerrainAsset::GetTerrain(DFSim::FTerrain& OutTerrain, FString& OutError) const
{
	DFSim::FByteReader Reader(Bytes.GetData(), Bytes.Num());
	if (!DFSim::FTerrain::Load(Reader, OutTerrain))
	{
		OutError = FString::Printf(TEXT("%s: the bytes are not terrain"), *GetPathName());
		return false;
	}
	return true;
}

bool DFSimTerrain::Bake(const FBakeSettings& Settings, const FBakeSampler& Sampler, DFSim::FTerrain& OutTerrain, FString& OutError)
{
	OutTerrain = DFSim::FTerrain();
	OutError.Reset();
	if (Settings.Width < 1 || Settings.Width > DFSim::FTerrain::MaxSide || Settings.Depth < 1 || Settings.Depth > DFSim::FTerrain::MaxSide)
	{
		OutError = FString::Printf(TEXT("the map is %d x %d cells, not 1 to %d on a side"), Settings.Width, Settings.Depth, DFSim::FTerrain::MaxSide);
		return false;
	}
	if (!Sampler.Height)
	{
		OutError = TEXT("there is nothing to take heights from");
		return false;
	}
	DFSim::FTerrain Terrain(Settings.Width, Settings.Depth);
	for (int32 Y = 0; Y <= Settings.Depth; ++Y)
	{
		for (int32 X = 0; X <= Settings.Width; ++X)
		{
			const TOptional<float> Sample = Sampler.Height(X, Y);
			if (!Sample.IsSet())
			{
				OutError = FString::Printf(TEXT("the source has no height at the point %d, %d"), X, Y);
				return false;
			}
			const float Meters = Sample.GetValue() - Settings.ZeroLevel;
			const float Whole = FMath::RoundToFloat(Meters);
			if (FMath::Abs(Meters - Whole) > Settings.Tolerance)
			{
				OutError = FString::Printf(TEXT("the height at the point %d, %d is %.3f, which is not a whole number of levels (within %.3f)"), X, Y, Meters, Settings.Tolerance);
				return false;
			}
			if (Whole < 0.0f || Whole >= static_cast<float>(DFSim::MaxLevels))
			{
				OutError = FString::Printf(TEXT("the height at the point %d, %d is level %d, not 0 to %d"), X, Y, static_cast<int32>(Whole), DFSim::MaxLevels - 1);
				return false;
			}
			Terrain.Heights[Y * (Settings.Width + 1) + X] = static_cast<int16>(Whole);
		}
	}
	for (int32 Y = 0; Y < Settings.Depth; ++Y)
	{
		for (int32 X = 0; X < Settings.Width; ++X)
		{
			const int32 Cell = Y * Settings.Width + X;
			Terrain.Kinds[Cell] = static_cast<uint8>(Sampler.Blocked && Sampler.Blocked(X, Y) >= Settings.Threshold ? DFSim::EGroundKind::Blocked : DFSim::EGroundKind::Buildable);
			Terrain.Resources[Cell] = Sampler.Ore && Sampler.Ore(X, Y) >= Settings.Threshold ? 1 : 0;
		}
	}
	if (!Terrain.IsValid())
	{
		OutError = TEXT("the baked terrain is not valid");
		return false;
	}
	OutTerrain = MoveTemp(Terrain);
	return true;
}

void DFSimTerrain::CheckHeights(const FBakeSettings& Settings, const FBakeSampler& Sampler, TArray<FHeightProblem>& OutProblems)
{
	OutProblems.Reset();
	if (!Sampler.Height)
	{
		return;
	}
	for (int32 Y = 0; Y <= Settings.Depth; ++Y)
	{
		for (int32 X = 0; X <= Settings.Width; ++X)
		{
			FHeightProblem Problem;
			Problem.X = X;
			Problem.Y = Y;
			const TOptional<float> Sample = Sampler.Height(X, Y);
			if (!Sample.IsSet())
			{
				OutProblems.Add(Problem);
				continue;
			}
			// The same tests as Bake, in the same order
			const float Meters = Sample.GetValue() - Settings.ZeroLevel;
			const float Whole = FMath::RoundToFloat(Meters);
			Problem.Meters = Meters;
			Problem.Level = FMath::Clamp(FMath::RoundToInt(Whole), 0, DFSim::MaxLevels - 1);
			if (FMath::Abs(Meters - Whole) > Settings.Tolerance)
			{
				Problem.Kind = EHeightProblem::NotWhole;
			}
			else if (Whole < 0.0f)
			{
				Problem.Kind = EHeightProblem::BelowZero;
			}
			else if (Whole >= static_cast<float>(DFSim::MaxLevels))
			{
				Problem.Kind = EHeightProblem::TooHigh;
			}
			else
			{
				continue;
			}
			OutProblems.Add(Problem);
		}
	}
}

FString DFSimTerrain::Describe(const FHeightProblem& Problem, const FBakeSettings& Settings)
{
	switch (Problem.Kind)
	{
	case EHeightProblem::NoHeight:
		return FString::Printf(TEXT("the point %d, %d is not on the Landscape"), Problem.X, Problem.Y);
	case EHeightProblem::NotWhole:
		return FString::Printf(TEXT("the point %d, %d is %.3f m, not a whole number of levels (within %.3f); it would go to level %d"), Problem.X, Problem.Y, Problem.Meters, Settings.Tolerance, Problem.Level);
	case EHeightProblem::BelowZero:
		return FString::Printf(TEXT("the point %d, %d is %.3f m, under level 0; it would go to level 0"), Problem.X, Problem.Y, Problem.Meters);
	case EHeightProblem::TooHigh:
		return FString::Printf(TEXT("the point %d, %d is %.3f m, at or over the build height of %d levels; it would go to level %d"), Problem.X, Problem.Y, Problem.Meters, DFSim::MaxLevels, Problem.Level);
	}
	return FString();
}
