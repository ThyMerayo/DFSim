// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Landscape.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "Misc/AutomationTest.h"
#include "RHI.h"
#include "UObject/Package.h"

#include "DFSimBakeTerrainCommandlet.h"
#include "DFSimLandscapeTools.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimLandscapeLayersTest, "DFSim.FactoryEditor.LandscapeEditLayers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDFSimLandscapeLayersTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("DFSimLandscapeLayersTest"), GetTransientPackage());
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	FString Error;
	ALandscape* Landscape = DFSimLandscapeTools::CreateLandscape(*World, DFSimLandscapeTools::FCreateRequest(), Error);
	if (!TestNotNull(*FString::Printf(TEXT("A Landscape (%s)"), *Error), Landscape))
	{
		return false;
	}
	TestEqual(TEXT("A new Landscape has the one edit layer"), Landscape->GetLayersConst().Num(), 1);

	// With the one layer there is nothing to compose: it reads as it is
	DFSimBakeTerrain::FRequest Request;
	Request.Settings.Width = 32;
	Request.Settings.Depth = 32;
	DFSimTerrain::FBakeSampler Sampler;
	TestTrue(*FString::Printf(TEXT("One layer is read (%s)"), *Error), DFSimBakeTerrain::MakeSampler(*World, Request, Sampler, Error));

	// A second layer with a hill in it
	const int32 Index = Landscape->CreateLayer(FName("Sculpt"));
	const ULandscapeEditLayerBase* Layer = Landscape->GetEditLayerConst(Index);
	if (!TestNotNull(TEXT("A second edit layer"), Layer))
	{
		return false;
	}
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	{
		FScopedSetLandscapeEditingLayer Scope(Landscape, Layer->GetGuid());
		FLandscapeEditDataInterface EditData(Info);
		const uint16 Value = LandscapeDataAccess::GetTexHeight(5.0f);
		EditData.SetHeightData(10, 10, 10, 10, &Value, 0, true);
		EditData.Flush();
	}
	TestEqual(TEXT("Two layers now"), Landscape->GetLayersConst().Num(), 2);

	// Where nothing renders the layers are not put together, so reading them would leave the hill out of the bake: that is refused, naming the layers. Where the editor
	// renders them (the test run without -nullrhi) they are composed first and the hill is read.
	int32 Moved = 0;
	TestFalse(TEXT("A Landscape of two layers is not snapped"), DFSimLandscapeTools::SnapHeights(*World, Request, Moved, Error));
	TestTrue(*FString::Printf(TEXT("Saying why (%s)"), *Error), Error.Contains(TEXT("2 edit layers")));
	DFSimTerrain::FBakeSampler Two;
	if (GUsingNullRHI)
	{
		TestFalse(TEXT("Edit layers are refused where nothing renders"), DFSimBakeTerrain::MakeSampler(*World, Request, Two, Error));
		TestTrue(*FString::Printf(TEXT("Saying so (%s)"), *Error), Error.Contains(TEXT("edit layers")) && Error.Contains(TEXT("2")));
		// What the preview does in an editor that renders by itself: it reads the heightmap as it is
		Request.bComposeLayers = false;
		TestTrue(TEXT("Without composing it reads"), DFSimBakeTerrain::MakeSampler(*World, Request, Two, Error));
	}
	else
	{
		TestTrue(*FString::Printf(TEXT("The layers are composed and read (%s)"), *Error), DFSimBakeTerrain::MakeSampler(*World, Request, Two, Error));
		TestEqual(TEXT("With the hill of the second layer in it"), Two.Height(10, 10).Get(-999.0f), 5.0f);
		TestEqual(TEXT("And the rest as it was"), Two.Height(20, 20).Get(-999.0f), 0.0f);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
