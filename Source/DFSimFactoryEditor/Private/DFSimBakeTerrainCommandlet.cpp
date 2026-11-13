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
#include "RHI.h"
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

namespace DFSimBakeTerrain
{
	FMapLoader::FMapLoader(UWorld& World, const FRequest& Request)
	{
		if (World.GetWorldPartition() == nullptr)
		{
			return;
		}
		const double Margin = 2.0 * Request.CellSize;
		const FBox Area(FVector(Request.OriginX - Margin, Request.OriginY - Margin, -HALF_WORLD_MAX), FVector(Request.OriginX + Request.Settings.Width * Request.CellSize + Margin, Request.OriginY + Request.Settings.Depth * Request.CellSize + Margin, HALF_WORLD_MAX));
		Shape = MakeUnique<FLoaderAdapterShape>(&World, Area, TEXT("DFSimTerrain"));
		Shape->SetUserCreated(true);
		Shape->Load();
	}

	FMapLoader::~FMapLoader()
	{
		if (Shape.IsValid())
		{
			Shape->Unload();
		}
	}

	ALandscapeProxy* FindLandscape(UWorld& World)
	{
		for (TActorIterator<ALandscapeProxy> It(&World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	FVector2D LatticeToQuad(const ALandscapeProxy& Landscape, const FRequest& Request, int32 X, int32 Y)
	{
		return FVector2D(Landscape.LandscapeActorToWorld().InverseTransformPosition(FVector(Request.OriginX + X * Request.CellSize, Request.OriginY + Y * Request.CellSize, 0.0f)));
	}

	namespace
	{
		// What the height sampler reads from: the heightmap around the map, once, and where the Landscape is
		struct FHeightSource
		{
			FTransform ToWorld;
			FRequest Request;
			TMap<FIntPoint, uint16> Heightmap;
			int32 LandMinX = 0;
			int32 LandMinY = 0;
			int32 LandMaxX = -1;
			int32 LandMaxY = -1;

			FVector2D ToQuads(int32 X, int32 Y) const
			{
				return FVector2D(ToWorld.InverseTransformPosition(FVector(Request.OriginX + X * Request.CellSize, Request.OriginY + Y * Request.CellSize, 0.0f)));
			}

			TOptional<float> HeightAt(int32 X, int32 Y) const
			{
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
						// The edit data answers with edge values past the Landscape, which would bake as ground that is not there: outside it there is no height
						const int32 PX = QX + DX;
						const int32 PY = QY + DY;
						const uint16* Value = PX >= LandMinX && PX <= LandMaxX && PY >= LandMinY && PY <= LandMaxY ? Heightmap.Find(FIntPoint(PX, PY)) : nullptr;
						if (Value == nullptr)
						{
							return TOptional<float>();
						}
						Local += Weight * LandscapeDataAccess::GetLocalHeight(*Value);
					}
				}
				// World units are centimeters, and the bake is in meters
				return TOptional<float>(static_cast<float>(ToWorld.TransformPosition(FVector(Quad.X, Quad.Y, Local)).Z) / 100.0f);
			}
		};
	} // namespace

	bool MakeSampler(UWorld& World, const FRequest& Request, DFSimTerrain::FBakeSampler& OutSampler, FString& OutError)
	{
		const DFSimTerrain::FBakeSettings& Settings = Request.Settings;
		ALandscapeProxy* Landscape = FindLandscape(World);
		if (Landscape == nullptr)
		{
			OutError = TEXT("the map has no Landscape");
			return false;
		}

		// Heights come from the edit data of the Landscape (its heightmap, in quads), not from collision, which a commandlet has not built: the lattice points are
		// mapped into the Landscape's own space and the heights around the area are read once
		ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
		if (Info == nullptr)
		{
			OutError = TEXT("the Landscape has no info");
			return false;
		}

		// A Landscape with edit layers has its final heightmap made by rendering them, which only a rendering editor does: with one layer there is nothing to compose, with
		// more a stale heightmap would bake without what is sculpted on the others, so that is refused where nothing renders
		ALandscape* Master = Info->LandscapeActor.Get();
		if (Master != nullptr && Request.bComposeLayers)
		{
			if (Master->GetLayersConst().Num() > 1 && GUsingNullRHI)
			{
				OutError = FString::Printf(TEXT("the Landscape has %d edit layers, which are put together by rendering them: run this in an editor that renders (not with -nullrhi), or merge the layers"), Master->GetLayersConst().Num());
				return false;
			}
			Master->ForceUpdateLayersContent();
		}
		const TSharedRef<FHeightSource> Source = MakeShared<FHeightSource>();
		Source->ToWorld = Landscape->LandscapeActorToWorld();
		Source->Request = Request;
		int32 MinX = MAX_int32;
		int32 MinY = MAX_int32;
		int32 MaxX = MIN_int32;
		int32 MaxY = MIN_int32;
		for (const FIntPoint Corner : {FIntPoint(0, 0), FIntPoint(Settings.Width, 0), FIntPoint(0, Settings.Depth), FIntPoint(Settings.Width, Settings.Depth)})
		{
			const FVector2D Quad = Source->ToQuads(Corner.X, Corner.Y);
			MinX = FMath::Min(MinX, FMath::FloorToInt(Quad.X));
			MinY = FMath::Min(MinY, FMath::FloorToInt(Quad.Y));
			MaxX = FMath::Max(MaxX, FMath::FloorToInt(Quad.X) + 1);
			MaxY = FMath::Max(MaxY, FMath::FloorToInt(Quad.Y) + 1);
		}
		{
			FLandscapeEditDataInterface EditData(Info);
			int32 X1 = MinX;
			int32 Y1 = MinY;
			int32 X2 = MaxX;
			int32 Y2 = MaxY;
			EditData.GetHeightData(X1, Y1, X2, Y2, Source->Heightmap);
		}
		if (Info->GetLandscapeExtent(Source->LandMinX, Source->LandMinY, Source->LandMaxX, Source->LandMaxY))
		{
			UE_LOG(LogDFSimBakeTerrain, Log, TEXT("The Landscape covers quads %d, %d to %d, %d; the map needs %d, %d to %d, %d; %d heights were read"), Source->LandMinX, Source->LandMinY, Source->LandMaxX, Source->LandMaxY, MinX, MinY, MaxX, MaxY, Source->Heightmap.Num());
		}
		else
		{
			Source->LandMinX = Source->LandMinY = 0;
			Source->LandMaxX = Source->LandMaxY = -1;
		}

		DFSimTerrain::FBakeSampler Sampler;
		Sampler.Height = [Source](int32 X, int32 Y) { return Source->HeightAt(X, Y); };
		const auto UseLayer = [&](const FString& Name, TFunction<float(int32, int32)>& OutLayer) {
			if (Name.IsEmpty())
			{
				return true;
			}
			ULandscapeLayerInfoObject* Layer = FindLayer(*Landscape, Name);
			if (Layer == nullptr)
			{
				OutError = FString::Printf(TEXT("the Landscape has no paint layer named %s"), *Name);
				return false;
			}
			OutLayer = [&World, Layer, Request](int32 X, int32 Y) {
				return LayerWeightAt(World, *Layer, FVector(Request.OriginX + (X + 0.5f) * Request.CellSize, Request.OriginY + (Y + 0.5f) * Request.CellSize, 0.0f));
			};
			return true;
		};
		if (!UseLayer(Request.BlockedLayer, Sampler.Blocked) || !UseLayer(Request.OreLayer, Sampler.Ore))
		{
			return false;
		}
		OutSampler = MoveTemp(Sampler);
		return true;
	}

	bool BakeWorld(UWorld& World, const FRequest& Request, DFSim::FTerrain& OutTerrain, FString& OutError)
	{
		DFSimTerrain::FBakeSampler Sampler;
		return MakeSampler(World, Request, Sampler, OutError) && DFSimTerrain::Bake(Request.Settings, Sampler, OutTerrain, OutError);
	}

	bool BakeToAsset(UWorld& World, const FRequest& Request, const FString& PackageName, UDFSimTerrainAsset*& OutAsset, FString& OutError)
	{
		OutAsset = nullptr;
		if (!FPackageName::IsValidLongPackageName(PackageName))
		{
			OutError = FString::Printf(TEXT("%s is not the name of an asset of the project"), *PackageName);
			return false;
		}
		DFSim::FTerrain Terrain;
		if (!BakeWorld(World, Request, Terrain, OutError))
		{
			return false;
		}
		OutAsset = DFSimAssetMaking::Make<UDFSimTerrainAsset>(PackageName, FPackageName::GetShortName(PackageName));
		OutAsset->SetTerrain(Terrain);
		return true;
	}
} // namespace DFSimBakeTerrain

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
	if (World == nullptr)
	{
		UE_LOG(LogDFSimBakeTerrain, Error, TEXT("The map %s has no world"), *Map);
		return 1;
	}
	DFSimBakeTerrain::FRequest Request;
	Request.Settings = Settings;
	Request.OriginX = OriginX;
	Request.OriginY = OriginY;
	Request.CellSize = CellSize;
	Request.BlockedLayer = BlockedName;
	Request.OreLayer = OreName;
	// A World Partition map streams its Landscape in pieces, and nothing is loaded in a commandlet until it is asked for: hold the part the map covers loaded
	const DFSimBakeTerrain::FMapLoader Loader(*World, Request);
	UDFSimTerrainAsset* Asset = nullptr;
	FString Error;
	if (!DFSimBakeTerrain::BakeToAsset(*World, Request, Out, Asset, Error))
	{
		UE_LOG(LogDFSimBakeTerrain, Error, TEXT("The terrain of %s cannot be baked: %s"), *Map, *Error);
		return 1;
	}
	if (!DFSimAssetMaking::Save(Asset, Error))
	{
		UE_LOG(LogDFSimBakeTerrain, Error, TEXT("%s"), *Error);
		return 1;
	}
	UE_LOG(LogDFSimBakeTerrain, Log, TEXT("Baked %d x %d cells of %s into %s, hash %s"), Width, Depth, *Map, *Out, *Asset->Hash);
	return 0;
}
