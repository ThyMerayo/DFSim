// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Landscape.h"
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
	if (!FPackageName::DoesPackageExist(Map) || !FEditorFileUtils::LoadMap(Map, false, false))
	{
		AddWarning(TEXT("The open world template is not there, so the World Partition case is not tried"));
		return true;
	}
	UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestNotNull(TEXT("A world"), World) || !TestNotNull(TEXT("That is partitioned"), World->GetWorldPartition()))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		// Leave the editor on an empty map, so that nothing of this one stays open
		GEditor->NewMap();
	};

	// Where the Landscape is: a map over its first piece
	DFSimBakeTerrain::FRequest Request;
	Request.Settings.Width = 8;
	Request.Settings.Depth = 8;
	Request.Settings.Tolerance = 1000.0f;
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
