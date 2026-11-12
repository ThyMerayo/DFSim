// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimTerrainPreview.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimTerrainPreviewTest, "DFSim.FactoryEditor.TerrainPreview", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDFSimTerrainPreviewTest::RunTest(const FString& Parameters)
{
	using namespace DFSimTerrainPreview;

	// 3 x 2 cells at 100 units from (1000, -200), zero level 2 m: heights are the column in meters from there, with 1.4 at the point 1, 1 and none at 3, 2; the cell 0, 0 is
	// blocked and the cell 1, 0 has ore
	DFSimBakeTerrain::FRequest Request;
	Request.Settings.Width = 3;
	Request.Settings.Depth = 2;
	Request.Settings.ZeroLevel = 2.0f;
	Request.OriginX = 1000.0f;
	Request.OriginY = -200.0f;
	DFSimTerrain::FBakeSampler Sampler;
	Sampler.Height = [](int32 X, int32 Y) -> TOptional<float> {
		if (X == 3 && Y == 2)
		{
			return TOptional<float>();
		}
		return TOptional<float>(2.0f + (X == 1 && Y == 1 ? 1.4f : static_cast<float>(X)));
	};
	Sampler.Blocked = [](int32 X, int32 Y) { return X == 0 && Y == 0 ? 1.0f : 0.0f; };
	Sampler.Ore = [](int32 X, int32 Y) { return X == 1 && Y == 0 ? 0.9f : 0.1f; };

	FPreview Preview;
	Build(Request, Sampler, Preview);
	TestEqual(TEXT("Two points are wrong"), Preview.Problems, 2);
	TestEqual(TEXT("One cell is blocked"), Preview.Blocked, 1);
	TestEqual(TEXT("And one has ore"), Preview.Ore, 1);

	// 17 edges of the lattice, two of which end at the point with no height, 2 for the cross and 4 for the diamond
	TestEqual(TEXT("The lines"), Preview.Lines.Num(), 15 + 2 + 4);
	int32 Orange = 0;
	int32 Green = 0;
	int32 Border = 0;
	int32 Red = 0;
	int32 Yellow = 0;
	for (const FLine& Line : Preview.Lines)
	{
		Orange += Line.Color == ProblemColor;
		Green += Line.Color == GoodColor;
		Red += Line.Color == BlockedColor;
		Yellow += Line.Color == OreColor;
		Border += Line.Color == GoodColor && Line.Thickness == 3.0f;
	}
	TestEqual(TEXT("Four edges meet at the point that is not whole"), Orange, 4);
	TestEqual(TEXT("The rest of the grid is green"), Green, 11);
	TestEqual(TEXT("A cross and a diamond"), Red, 2);
	TestEqual(TEXT("Of their own colors"), Yellow, 4);
	TestEqual(TEXT("Eight border edges are drawn thicker"), Border, 8);

	// Markers: red on the point at its own height, purple where there is none, at the zero level
	if (TestEqual(TEXT("Two markers"), Preview.Markers.Num(), 2))
	{
		TestTrue(TEXT("At the point"), Preview.Markers[0].Color == FColor::Red && Preview.Markers[0].Location.Equals(FVector(1100.0, -100.0, 340.0), 0.01));
		TestTrue(TEXT("And where there is none"), Preview.Markers[1].Color != FColor::Red && Preview.Markers[1].Location.Equals(FVector(1300.0, 0.0, 200.0), 0.01));
	}
	TestTrue(TEXT("Lines are at the heights of the points, in world units, from the origin"), Preview.Lines.ContainsByPredicate([](const FLine& Line) { return Line.A.Equals(FVector(1000.0, -200.0, 200.0), 0.01) && Line.B.Equals(FVector(1100.0, -200.0, 300.0), 0.01); }));
	TestTrue(TEXT("The summary says it"), Summarize(Preview, Request).Contains(TEXT("2 points")));

	// Nothing to show without heights or a size
	Build(Request, DFSimTerrain::FBakeSampler(), Preview);
	TestTrue(TEXT("No sampler, no overlay"), Preview.Lines.IsEmpty() && Preview.Markers.IsEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
