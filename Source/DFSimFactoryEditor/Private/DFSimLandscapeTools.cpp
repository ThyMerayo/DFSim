// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimLandscapeTools.h"

#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeEdit.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "UObject/Package.h"

#include "DFSimAssetMaking.h"

namespace
{
	// The layer info of a paint layer: an asset in the folder (the one that is there, if it is) or, with no folder, an object in memory
	ULandscapeLayerInfoObject* MakeLayerInfo(const FString& Folder, const FString& Name, FString& OutError)
	{
		ULandscapeLayerInfoObject* Info = nullptr;
		if (Folder.IsEmpty())
		{
			Info = NewObject<ULandscapeLayerInfoObject>(GetTransientPackage());
		}
		else
		{
			if (!FPackageName::IsValidLongPackageName(Folder))
			{
				OutError = FString::Printf(TEXT("%s is not a folder of the project"), *Folder);
				return nullptr;
			}
			const FString AssetName = Name + TEXT("_LayerInfo");
			Info = DFSimAssetMaking::Make<ULandscapeLayerInfoObject>(Folder / AssetName, AssetName);
		}
		Info->SetLayerName(FName(*Name), false);
		Info->SetBlendMethod(ELandscapeTargetLayerBlendMethod::None, false);
		if (!Folder.IsEmpty() && !DFSimAssetMaking::Save(Info, OutError))
		{
			return nullptr;
		}
		return Info;
	}
} // namespace

namespace DFSimLandscapeTools
{
	ALandscape* CreateLandscape(UWorld& World, const FCreateRequest& Request, FString& OutError)
	{
		if (Request.Width < 1 || Request.Depth < 1 || Request.CellSize <= 0.0f)
		{
			OutError = TEXT("the map needs a size and a cell");
			return nullptr;
		}
		for (TActorIterator<ALandscapeProxy> It(&World); It; ++It)
		{
			OutError = TEXT("the map already has a Landscape");
			return nullptr;
		}
		if (!Request.BlockedLayer.IsEmpty() && Request.BlockedLayer == Request.OreLayer)
		{
			OutError = TEXT("the blocked and ore layers need different names");
			return nullptr;
		}

		// The layers come first, so that a failure leaves the world as it was
		TArray<TPair<FName, ULandscapeLayerInfoObject*>> Layers;
		for (const FString& Name : {Request.BlockedLayer, Request.OreLayer})
		{
			if (!Name.IsEmpty())
			{
				ULandscapeLayerInfoObject* LayerInfo = MakeLayerInfo(Request.LayerFolder, Name, OutError);
				if (LayerInfo == nullptr)
				{
					return nullptr;
				}
				Layers.Emplace(FName(*Name), LayerInfo);
			}
		}

		const int32 PointsX = FMath::DivideAndRoundUp(Request.Width, ComponentQuads) * ComponentQuads + 1;
		const int32 PointsY = FMath::DivideAndRoundUp(Request.Depth, ComponentQuads) * ComponentQuads + 1;

		// The actor sits at the zero level: a height value of 32768 is the actor's own height
		ALandscape* Landscape = World.SpawnActor<ALandscape>(FVector(Request.OriginX, Request.OriginY, Request.ZeroLevel * 100.0f), FRotator::ZeroRotator);
		if (Landscape == nullptr)
		{
			OutError = TEXT("the Landscape could not be spawned");
			return nullptr;
		}
		Landscape->SetActorRelativeScale3D(FVector(Request.CellSize, Request.CellSize, 100.0));
		TArray<uint16> Heights;
		Heights.Init(32768, PointsX * PointsY);
		TMap<FGuid, TArray<uint16>> HeightData;
		HeightData.Add(FGuid(), MoveTemp(Heights));
		TMap<FGuid, TArray<FLandscapeImportLayerInfo>> LayerData;
		LayerData.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());
		Landscape->Import(FGuid::NewGuid(), 0, 0, PointsX - 1, PointsY - 1, 1, ComponentQuads, HeightData, TEXT(""), LayerData, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
		ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
		if (Info == nullptr)
		{
			World.DestroyActor(Landscape);
			OutError = TEXT("the Landscape has no info");
			return nullptr;
		}
		Info->UpdateLayerInfoMap(Landscape);
		for (const TPair<FName, ULandscapeLayerInfoObject*>& Layer : Layers)
		{
			Landscape->AddTargetLayer(Layer.Key, FLandscapeTargetLayerSettings(Layer.Value));
			Info->UpdateLayerInfoMap(Landscape);
		}
		return Landscape;
	}
} // namespace DFSimLandscapeTools
