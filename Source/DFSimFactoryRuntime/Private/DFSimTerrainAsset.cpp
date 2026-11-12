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
