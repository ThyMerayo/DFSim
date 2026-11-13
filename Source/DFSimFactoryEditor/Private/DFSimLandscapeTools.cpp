// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimLandscapeTools.h"

#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "LandscapeProxy.h"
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

	bool CheckHeights(UWorld& World, const DFSimBakeTerrain::FRequest& Request, TArray<DFSimTerrain::FHeightProblem>& OutProblems, FString& OutError)
	{
		DFSimBakeTerrain::FRequest HeightsOnly = Request;
		HeightsOnly.BlockedLayer.Reset();
		HeightsOnly.OreLayer.Reset();
		DFSimTerrain::FBakeSampler Sampler;
		if (!DFSimBakeTerrain::MakeSampler(World, HeightsOnly, Sampler, OutError))
		{
			return false;
		}
		DFSimTerrain::CheckHeights(Request.Settings, Sampler, OutProblems);
		return true;
	}

	bool SnapHeights(UWorld& World, const DFSimBakeTerrain::FRequest& Request, int32& OutMoved, FString& OutError)
	{
		OutMoved = 0;
		// A write goes to one edit layer, and the others would still add to it, so the height that comes out would not be the one set: a Landscape of several layers is
		// not snapped
		const ALandscapeProxy* Existing = DFSimBakeTerrain::FindLandscape(World);
		const ALandscape* Master = Existing != nullptr && Existing->GetLandscapeInfo() != nullptr ? Existing->GetLandscapeInfo()->LandscapeActor.Get() : nullptr;
		if (Master != nullptr && Master->GetLayersConst().Num() > 1)
		{
			OutError = FString::Printf(TEXT("the Landscape has %d edit layers, and a height set in one of them would still have the others added to it: snap before the layers are added, or merge them"), Master->GetLayersConst().Num());
			return false;
		}
		TArray<DFSimTerrain::FHeightProblem> Problems;
		if (!CheckHeights(World, Request, Problems, OutError))
		{
			return false;
		}
		ALandscapeProxy* Landscape = DFSimBakeTerrain::FindLandscape(World);
		ULandscapeInfo* Info = Landscape != nullptr ? Landscape->GetLandscapeInfo() : nullptr;
		if (Info == nullptr)
		{
			OutError = TEXT("the Landscape has no info");
			return false;
		}
		const FTransform ToWorld = Landscape->LandscapeActorToWorld();

		// Every point is found and placed on a vertex before anything is touched
		struct FMove
		{
			FIntPoint Quad;
			uint16 Value;
		};
		TArray<FMove> Moves;
		for (const DFSimTerrain::FHeightProblem& Problem : Problems)
		{
			if (Problem.Kind == DFSimTerrain::EHeightProblem::NoHeight)
			{
				OutError = DFSimTerrain::Describe(Problem, Request.Settings);
				return false;
			}
			const FVector2D Quad = DFSimBakeTerrain::LatticeToQuad(*Landscape, Request, Problem.X, Problem.Y);
			const FIntPoint Vertex(FMath::RoundToInt(Quad.X), FMath::RoundToInt(Quad.Y));
			if (FMath::Abs(Quad.X - Vertex.X) > 0.001 || FMath::Abs(Quad.Y - Vertex.Y) > 0.001)
			{
				OutError = FString::Printf(TEXT("the point %d, %d is not on a vertex of the Landscape (it is at %.2f, %.2f quads), so its height cannot be set"), Problem.X, Problem.Y, Quad.X, Quad.Y);
				return false;
			}
			// World units are centimeters, and the level is counted from the zero level
			FVector Place = ToWorld.TransformPosition(FVector(Quad.X, Quad.Y, 0.0));
			Place.Z = (Request.Settings.ZeroLevel + Problem.Level) * 100.0f;
			const FVector Local = ToWorld.InverseTransformPosition(Place);
			Moves.Add({Vertex, LandscapeDataAccess::GetTexHeight(static_cast<float>(Local.Z))});
		}
		if (Moves.IsEmpty())
		{
			return true;
		}

		// One read and one write of the area that holds them
		FIntRect Area(MAX_int32, MAX_int32, MIN_int32, MIN_int32);
		for (const FMove& Move : Moves)
		{
			Area.Min.X = FMath::Min(Area.Min.X, Move.Quad.X);
			Area.Min.Y = FMath::Min(Area.Min.Y, Move.Quad.Y);
			Area.Max.X = FMath::Max(Area.Max.X, Move.Quad.X);
			Area.Max.Y = FMath::Max(Area.Max.Y, Move.Quad.Y);
		}
		const int32 Columns = Area.Max.X - Area.Min.X + 1;
		TArray<uint16> Data;
		Data.SetNumZeroed(Columns * (Area.Max.Y - Area.Min.Y + 1));
		FLandscapeEditDataInterface EditData(Info);
		int32 X1 = Area.Min.X;
		int32 Y1 = Area.Min.Y;
		int32 X2 = Area.Max.X;
		int32 Y2 = Area.Max.Y;
		EditData.GetHeightData(X1, Y1, X2, Y2, Data.GetData(), 0);
		if (X1 != Area.Min.X || Y1 != Area.Min.Y || X2 != Area.Max.X || Y2 != Area.Max.Y)
		{
			OutError = TEXT("the heights of the Landscape could not be read where they are to be set");
			return false;
		}
		for (const FMove& Move : Moves)
		{
			Data[(Move.Quad.Y - Area.Min.Y) * Columns + (Move.Quad.X - Area.Min.X)] = Move.Value;
		}
		EditData.SetHeightData(X1, Y1, X2, Y2, Data.GetData(), 0, true);
		EditData.Flush();
		OutMoved = Moves.Num();
		return true;
	}
} // namespace DFSimLandscapeTools
