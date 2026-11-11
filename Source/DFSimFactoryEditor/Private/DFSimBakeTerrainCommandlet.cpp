// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimBakeTerrainCommandlet.h"

#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "LandscapeProxy.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "WorldPartition/LoaderAdapter/LoaderAdapterShape.h"
#include "WorldPartition/WorldPartition.h"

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
	// A World Partition map streams its Landscape in pieces, and nothing is loaded in a commandlet until it is asked for: load the whole map
	TUniquePtr<FLoaderAdapterShape> Everything;
	if (World != nullptr && World->GetWorldPartition() != nullptr)
	{
		Everything = MakeUnique<FLoaderAdapterShape>(World, FBox(FVector(-HALF_WORLD_MAX), FVector(HALF_WORLD_MAX)), TEXT("DFSimBakeTerrain"));
		Everything->SetUserCreated(true);
		Everything->Load();
	}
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

	// Heights come from the edit data of the Landscape (its heightmap, in quads), not from collision, which a commandlet has not built: the lattice points are
	// mapped into the Landscape's own space and the heights around the area are read once
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	if (Info == nullptr)
	{
		UE_LOG(LogDFSimBakeTerrain, Error, TEXT("The Landscape of %s has no info"), *Map);
		return 1;
	}
	const FTransform ToWorld = Landscape->LandscapeActorToWorld();
	const auto ToQuads = [&](int32 X, int32 Y) {
		return FVector2D(ToWorld.InverseTransformPosition(FVector(OriginX + X * CellSize, OriginY + Y * CellSize, 0.0f)));
	};
	int32 MinX = MAX_int32;
	int32 MinY = MAX_int32;
	int32 MaxX = MIN_int32;
	int32 MaxY = MIN_int32;
	for (const FIntPoint Corner : {FIntPoint(0, 0), FIntPoint(Width, 0), FIntPoint(0, Depth), FIntPoint(Width, Depth)})
	{
		const FVector2D Quad = ToQuads(Corner.X, Corner.Y);
		MinX = FMath::Min(MinX, FMath::FloorToInt(Quad.X));
		MinY = FMath::Min(MinY, FMath::FloorToInt(Quad.Y));
		MaxX = FMath::Max(MaxX, FMath::FloorToInt(Quad.X) + 1);
		MaxY = FMath::Max(MaxY, FMath::FloorToInt(Quad.Y) + 1);
	}
	TMap<FIntPoint, uint16> Heightmap;
	{
		FLandscapeEditDataInterface EditData(Info);
		int32 X1 = MinX;
		int32 Y1 = MinY;
		int32 X2 = MaxX;
		int32 Y2 = MaxY;
		EditData.GetHeightData(X1, Y1, X2, Y2, Heightmap);
	}
	int32 LandMinX, LandMinY, LandMaxX, LandMaxY;
	if (Info->GetLandscapeExtent(LandMinX, LandMinY, LandMaxX, LandMaxY))
	{
		UE_LOG(LogDFSimBakeTerrain, Log, TEXT("The Landscape covers quads %d, %d to %d, %d; the map needs %d, %d to %d, %d; %d heights were read"), LandMinX, LandMinY, LandMaxX, LandMaxY, MinX, MinY, MaxX, MaxY, Heightmap.Num());
	}

	DFSimTerrain::FBakeSampler Sampler;
	Sampler.Height = [&](int32 X, int32 Y) -> TOptional<float> {
		const FVector2D Quad = ToQuads(X, Y);
		const int32 QX = FMath::FloorToInt(Quad.X);
		const int32 QY = FMath::FloorToInt(Quad.Y);
		const float FX = static_cast<float>(Quad.X - QX);
		const float FY = static_cast<float>(Quad.Y - QY);
		float Local = 0.0f;
		for (int32 DY = 0; DY <= 1; ++DY)
		{
			for (int32 DX = 0; DX <= 1; ++DX)
			{
				const float Weight = (DX == 0 ? 1.0f - FX : FX) * (DY == 0 ? 1.0f - FY : FY);
				if (Weight <= 0.0f)
				{
					continue;
				}
				const uint16* Value = Heightmap.Find(FIntPoint(QX + DX, QY + DY));
				if (Value == nullptr)
				{
					return TOptional<float>();
				}
				Local += Weight * LandscapeDataAccess::GetLocalHeight(*Value);
			}
		}
		// World units are centimeters, and the bake is in meters
		return TOptional<float>(static_cast<float>(ToWorld.TransformPosition(FVector(Quad.X, Quad.Y, Local)).Z) / 100.0f);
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
