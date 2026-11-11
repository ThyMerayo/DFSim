// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimBakeTerrainCommandlet.h"

#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "LandscapeProxy.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"

#include "DFSimAssetMaking.h"
#include "DFSimTerrainAsset.h"

DEFINE_LOG_CATEGORY_STATIC(LogDFSimBakeTerrain, Log, All);

namespace
{
	// The layer of a Landscape with that name, or null
	ULandscapeLayerInfoObject* FindLayer(const ALandscapeProxy& Landscape, const FString& Name)
	{
		const ULandscapeInfo* Info = Landscape.GetLandscapeInfo();
		if (Info != nullptr)
		{
			for (const FLandscapeInfoLayerSettings& Layer : Info->Layers)
			{
				if (Layer.LayerName.ToString() == Name)
				{
					return Layer.LayerInfoObj;
				}
			}
		}
		return nullptr;
	}

	// The weight of a paint layer at a place, 0 where no component of the Landscape is
	float LayerWeightAt(UWorld& World, ULandscapeLayerInfoObject& Layer, const FVector& Location)
	{
		for (TActorIterator<ALandscapeProxy> It(&World); It; ++It)
		{
			for (ULandscapeComponent* Component : It->LandscapeComponents)
			{
				if (Component != nullptr && Component->Bounds.GetBox().IsInsideXY(Location))
				{
					return Component->GetLayerWeightAtLocation(Location, &Layer, nullptr, true);
				}
			}
		}
		return 0.0f;
	}
} // namespace

int32 UDFSimBakeTerrainCommandlet::Main(const FString& Params)
{
	FString Map;
	FString Out;
	FString BlockedName;
	FString OreName;
	int32 Width = 32;
	int32 Depth = 32;
	float OriginX = 0.0f;
	float OriginY = 0.0f;
	float CellSize = 100.0f;
	DFSimTerrain::FBakeSettings Settings;
	FParse::Value(*Params, TEXT("Map="), Map);
	FParse::Value(*Params, TEXT("Out="), Out);
	FParse::Value(*Params, TEXT("BlockedLayer="), BlockedName);
	FParse::Value(*Params, TEXT("OreLayer="), OreName);
	FParse::Value(*Params, TEXT("Width="), Width);
	FParse::Value(*Params, TEXT("Depth="), Depth);
	FParse::Value(*Params, TEXT("OriginX="), OriginX);
	FParse::Value(*Params, TEXT("OriginY="), OriginY);
	FParse::Value(*Params, TEXT("CellSize="), CellSize);
	FParse::Value(*Params, TEXT("Zero="), Settings.ZeroLevel);
	FParse::Value(*Params, TEXT("Tolerance="), Settings.Tolerance);
	Settings.Width = Width;
	Settings.Depth = Depth;

	if (Map.IsEmpty() || Out.IsEmpty() || !FPackageName::IsValidLongPackageName(Out) || CellSize <= 0.0f)
	{
		UE_LOG(LogDFSimBakeTerrain, Error, TEXT("Usage: -run=DFSimBakeTerrain -Map=/Game/Maps/Map -Out=/Game/Path/DA_Terrain [-Width -Depth -OriginX -OriginY -CellSize -Zero -Tolerance -BlockedLayer -OreLayer]"));
		return 1;
	}
	if (!FPackageName::DoesPackageExist(Map) || !FEditorFileUtils::LoadMap(Map, false, false))
	{
		UE_LOG(LogDFSimBakeTerrain, Error, TEXT("The map %s could not be loaded"), *Map);
		return 1;
	}
	UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;
	ALandscapeProxy* Landscape = nullptr;
	if (World != nullptr)
	{
		for (TActorIterator<ALandscapeProxy> It(World); It && Landscape == nullptr; ++It)
		{
			Landscape = *It;
		}
	}
	if (Landscape == nullptr)
	{
		UE_LOG(LogDFSimBakeTerrain, Error, TEXT("The map %s has no Landscape"), *Map);
		return 1;
	}

	DFSimTerrain::FBakeSampler Sampler;
	Sampler.Height = [&](int32 X, int32 Y) -> TOptional<float> {
		const TOptional<float> Height = Landscape->GetHeightAtLocation(FVector(OriginX + X * CellSize, OriginY + Y * CellSize, 0.0f), EHeightfieldSource::Editor);
		// World units are centimeters, and the bake is in meters
		return Height.IsSet() ? TOptional<float>(Height.GetValue() / 100.0f) : TOptional<float>();
	};
	const auto UseLayer = [&](const FString& Name, TFunction<float(int32, int32)>& OutSampler) {
		if (Name.IsEmpty())
		{
			return true;
		}
		ULandscapeLayerInfoObject* Layer = FindLayer(*Landscape, Name);
		if (Layer == nullptr)
		{
			UE_LOG(LogDFSimBakeTerrain, Error, TEXT("The Landscape has no paint layer named %s"), *Name);
			return false;
		}
		OutSampler = [World, Layer, OriginX, OriginY, CellSize](int32 X, int32 Y) {
			return LayerWeightAt(*World, *Layer, FVector(OriginX + (X + 0.5f) * CellSize, OriginY + (Y + 0.5f) * CellSize, 0.0f));
		};
		return true;
	};
	if (!UseLayer(BlockedName, Sampler.Blocked) || !UseLayer(OreName, Sampler.Ore))
	{
		return 1;
	}

	DFSim::FTerrain Terrain;
	FString Error;
	if (!DFSimTerrain::Bake(Settings, Sampler, Terrain, Error))
	{
		UE_LOG(LogDFSimBakeTerrain, Error, TEXT("The terrain of %s cannot be baked: %s"), *Map, *Error);
		return 1;
	}
	UDFSimTerrainAsset* Asset = DFSimAssetMaking::Make<UDFSimTerrainAsset>(Out, FPackageName::GetShortName(Out));
	Asset->SetTerrain(Terrain);
	if (!DFSimAssetMaking::Save(Asset, Error))
	{
		UE_LOG(LogDFSimBakeTerrain, Error, TEXT("%s"), *Error);
		return 1;
	}
	UE_LOG(LogDFSimBakeTerrain, Log, TEXT("Baked %d x %d cells of %s into %s, hash %s"), Width, Depth, *Map, *Out, *Asset->Hash);
	return 0;
}
