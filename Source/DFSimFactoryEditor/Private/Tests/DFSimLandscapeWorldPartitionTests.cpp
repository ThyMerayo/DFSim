// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "WorldPartition/WorldPartition.h"

#include "DFSimBakeTerrainCommandlet.h"
#include "DFSimLandscapeTools.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimLandscapeWorldPartitionTest, "DFSim.FactoryEditor.LandscapeWorldPartition", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDFSimLandscapeWorldPartitionTest::RunTest(const FString& Parameters)
{
	// The engine's open world template is a World Partition map with a Landscape of proxies, which comes in pieces
	const FString Map = TEXT("/Engine/Maps/Templates/OpenWorld");
	if (!FPackageName::DoesPackageExist(Map))
	{
		AddWarning(TEXT("The open world template is not there, so the World Partition case is not tried"));
		return true;
	}

	// The map the editor has open now, to be open again afterwards (loading the template replaces it)
	FString PreviousMap;
	if (GEditor != nullptr)
	{
		const UWorld* Previous = GEditor->GetEditorWorldContext().World();
		if (Previous != nullptr && Previous->GetOutermost() != nullptr)
		{
			if (Previous->GetOutermost()->IsDirty())
			{
				AddInfo(TEXT("The open map has unsaved changes, which loading the open world template would lose, so the World Partition case is skipped (save the map to run it)"));
				return true;
			}
			const FString Name = Previous->GetOutermost()->GetName();
			if (FPackageName::DoesPackageExist(Name))
			{
				PreviousMap = Name;
			}
		}
	}
	if (!FEditorFileUtils::LoadMap(Map, false, false))
	{
		AddWarning(TEXT("The open world template could not be loaded, so the World Partition case is not tried"));
		return true;
	}
	UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestNotNull(TEXT("A world"), World) || !TestNotNull(TEXT("That is partitioned"), World->GetWorldPartition()))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		// Leave the editor on the map it had, or on an empty one if that was not a saved map, so that nothing of this one stays open
		if (PreviousMap.IsEmpty() || !FEditorFileUtils::LoadMap(PreviousMap, false, false))
		{
			GEditor->NewMap();
		}
	};

	// Where the Landscape is: a map over its first piece
	DFSimBakeTerrain::FRequest Request;
	Request.Settings.Width = 8;
	Request.Settings.Depth = 8;
	Request.Settings.Tolerance = 1000.0f;
	// The template's Landscape has two edit layers, which a run without rendering cannot put together: it is read as its heightmap is
	Request.bComposeLayers = false;
	TArray<DFSimTerrain::FHeightProblem> Problems;
	FString Error;
	{
		const bool bRead = DFSimLandscapeTools::CheckHeights(*World, Request, Problems, Error);
		AddInfo(FString::Printf(TEXT("Without the loader: read %d, %d problems, %s"), bRead ? 1 : 0, Problems.Num(), *Error));
	}
	{
		const DFSimBakeTerrain::FMapLoader Loader(*World, Request);
		TestTrue(TEXT("The map is held loaded"), Loader.IsLoading());
		TestTrue(*FString::Printf(TEXT("The Landscape of the template is read (%s)"), *Error), DFSimLandscapeTools::CheckHeights(*World, Request, Problems, Error));
		AddInfo(FString::Printf(TEXT("%d of the points of an 8 x 8 map at the origin have no height or are not whole"), Problems.Num()));
	}

	// A map over the whole of the template's Landscape, which is several proxies: it is read through all of them
	{
		ALandscapeProxy* First = DFSimBakeTerrain::FindLandscape(*World);
		TestNotNull(TEXT("The template has a Landscape"), First);
		ULandscapeInfo* Info = First != nullptr ? First->GetLandscapeInfo() : nullptr;
		int32 MinX = 0;
		int32 MinY = 0;
		int32 MaxX = -1;
		int32 MaxY = -1;
		if (Info != nullptr && Info->GetLandscapeExtent(MinX, MinY, MaxX, MaxY))
		{
			const FTransform ToWorld = First->LandscapeActorToWorld();
			const FVector Corner = ToWorld.TransformPosition(FVector(MinX + 1, MinY + 1, 0.0));
			DFSimBakeTerrain::FRequest Whole;
			Whole.Settings.Width = 32;
			Whole.Settings.Depth = 32;
			Whole.Settings.Tolerance = 1000.0f;
			Whole.bComposeLayers = false;
			Whole.OriginX = static_cast<float>(Corner.X);
			Whole.OriginY = static_cast<float>(Corner.Y);
			Whole.CellSize = static_cast<float>((MaxX - MinX - 2) * ToWorld.GetScale3D().X / 32.0);
			const DFSimBakeTerrain::FMapLoader Loader(*World, Whole);
			int32 Proxies = 0;
			for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
			{
				++Proxies;
			}
			TestTrue(*FString::Printf(TEXT("The template's Landscape is several proxies (%d)"), Proxies), Proxies > 1);
			TestTrue(*FString::Printf(TEXT("It is read across them (%s)"), *Error), DFSimLandscapeTools::CheckHeights(*World, Whole, Problems, Error));
			TestEqual(TEXT("Every point of a map over all of it has a height"), Problems.Num(), 0);
		}
	}

	// A Landscape made by the tool, in the partitioned world with the template's removed
	TArray<ALandscapeProxy*> Landscapes;
	{
		const DFSimBakeTerrain::FMapLoader Loader(*World, Request);
		for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
		{
			Landscapes.Add(*It);
		}
		for (ALandscapeProxy* Landscape : Landscapes)
		{
			World->DestroyActor(Landscape);
		}
	}
	DFSimLandscapeTools::FCreateRequest Create;
	Create.Width = 8;
	Create.Depth = 8;
	ALandscape* Made = DFSimLandscapeTools::CreateLandscape(*World, Create, Error);
	if (TestNotNull(*FString::Printf(TEXT("A Landscape is made in a partitioned world (%s)"), *Error), Made))
	{
		const DFSimBakeTerrain::FMapLoader Loader(*World, Request);
		Request.Settings.Tolerance = 0.05f;
		TestTrue(*FString::Printf(TEXT("It is checked (%s)"), *Error), DFSimLandscapeTools::CheckHeights(*World, Request, Problems, Error));
		TestEqual(TEXT("And is flat on whole levels"), Problems.Num(), 0);
		DFSim::FTerrain Terrain;
		TestTrue(*FString::Printf(TEXT("And bakes (%s)"), *Error), DFSimBakeTerrain::BakeWorld(*World, Request, Terrain, Error));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
