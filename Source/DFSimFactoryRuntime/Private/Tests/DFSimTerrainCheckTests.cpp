// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Misc/AutomationTest.h"

#include "DFSimTerrainAsset.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimTerrainCheckTest, "DFSim.FactoryRuntime.Terrain.CheckHeights", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDFSimTerrainCheckTest::RunTest(const FString& Parameters)
{
	using namespace DFSimTerrain;

	FBakeSettings Settings;
	Settings.Width = 4;
	Settings.Depth = 3;
	Settings.ZeroLevel = 10.0f;

	// Meters, as the source says them: mostly right, with one of each thing wrong
	FBakeSampler Sampler;
	Sampler.Height = [](int32 X, int32 Y) -> TOptional<float> {
		if (X == 1 && Y == 0)
		{
			return TOptional<float>(12.4f);
		}
		if (X == 2 && Y == 1)
		{
			return TOptional<float>(8.0f);
		}
		if (X == 3 && Y == 1)
		{
			return TOptional<float>(10.0f + DFSim::MaxLevels);
		}
		if (X == 4 && Y == 3)
		{
			return TOptional<float>();
		}
		if (X == 0 && Y == 2)
		{
			return TOptional<float>(13.04f);
		}
		return TOptional<float>(10.0f + X);
	};

	TArray<FHeightProblem> Problems;
	CheckHeights(Settings, Sampler, Problems);
	if (!TestEqual(TEXT("Four problems, and the point within the tolerance is none"), Problems.Num(), 4))
	{
		return false;
	}
	TestTrue(TEXT("Row by row: 12.4 is not whole"), Problems[0].X == 1 && Problems[0].Y == 0 && Problems[0].Kind == EHeightProblem::NotWhole && Problems[0].Level == 2);
	TestTrue(TEXT("Under the zero level"), Problems[1].X == 2 && Problems[1].Y == 1 && Problems[1].Kind == EHeightProblem::BelowZero && Problems[1].Level == 0 && FMath::IsNearlyEqual(Problems[1].Meters, -2.0f));
	TestTrue(TEXT("At the build height"), Problems[2].X == 3 && Problems[2].Kind == EHeightProblem::TooHigh && Problems[2].Level == DFSim::MaxLevels - 1);
	TestTrue(TEXT("No height at the last point"), Problems[3].X == 4 && Problems[3].Y == 3 && Problems[3].Kind == EHeightProblem::NoHeight && Problems[3].Level == -1);
	for (const FHeightProblem& Problem : Problems)
	{
		TestFalse(TEXT("Each is told in words"), Describe(Problem, Settings).IsEmpty());
	}

	// The first of them is the one the bake gives
	DFSim::FTerrain Terrain;
	FString Error;
	TestFalse(TEXT("The bake refuses"), Bake(Settings, Sampler, Terrain, Error));
	TestTrue(*FString::Printf(TEXT("With the first point (%s)"), *Error), Error.Contains(TEXT("1, 0")));

	// A source with the levels the check gives is baked
	FBakeSampler Fixed;
	Fixed.Height = [&](int32 X, int32 Y) -> TOptional<float> {
		for (const FHeightProblem& Problem : Problems)
		{
			if (Problem.X == X && Problem.Y == Y)
			{
				return Problem.Level >= 0 ? TOptional<float>(Settings.ZeroLevel + Problem.Level) : TOptional<float>(Settings.ZeroLevel);
			}
		}
		return Sampler.Height(X, Y);
	};
	TArray<FHeightProblem> After;
	CheckHeights(Settings, Fixed, After);
	TestEqual(TEXT("Nothing is left"), After.Num(), 0);
	TestTrue(*FString::Printf(TEXT("And it bakes (%s)"), *Error), Bake(Settings, Fixed, Terrain, Error));

	// Without a height source there is nothing to check
	CheckHeights(Settings, FBakeSampler(), After);
	TestEqual(TEXT("No sampler"), After.Num(), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
