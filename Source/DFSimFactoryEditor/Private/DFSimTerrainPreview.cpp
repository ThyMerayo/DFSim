// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimTerrainPreview.h"

#include "DrawDebugHelpers.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Tickable.h"

#include "DFSimTerrainSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogDFSimTerrainPreview, Log, All);

namespace DFSimTerrainPreview
{
	void Build(const DFSimBakeTerrain::FRequest& Request, const DFSimTerrain::FBakeSampler& Sampler, FPreview& OutPreview)
	{
		OutPreview = FPreview();
		const DFSimTerrain::FBakeSettings& Settings = Request.Settings;
		if (!Sampler.Height || Settings.Width < 1 || Settings.Depth < 1)
		{
			return;
		}
		const int32 Columns = Settings.Width + 1;
		TArray<TOptional<float>> Heights;
		Heights.SetNum(Columns * (Settings.Depth + 1));
		for (int32 Y = 0; Y <= Settings.Depth; ++Y)
		{
			for (int32 X = 0; X <= Settings.Width; ++X)
			{
				Heights[Y * Columns + X] = Sampler.Height(X, Y);
			}
		}
		TArray<DFSimTerrain::FHeightProblem> Problems;
		DFSimTerrain::CheckHeights(Settings, Sampler, Problems);
		TSet<int32> Wrong;
		for (const DFSimTerrain::FHeightProblem& Problem : Problems)
		{
			Wrong.Add(Problem.Y * Columns + Problem.X);
			FMarker Marker;
			Marker.Color = Problem.Kind == DFSimTerrain::EHeightProblem::NoHeight ? FColor(170, 60, 220) : FColor::Red;
			Marker.Size = 14.0f;
			Marker.Location = FVector(Request.OriginX + Problem.X * Request.CellSize, Request.OriginY + Problem.Y * Request.CellSize, (Problem.Kind == DFSimTerrain::EHeightProblem::NoHeight ? Settings.ZeroLevel : Heights[Problem.Y * Columns + Problem.X].GetValue()) * 100.0f);
			OutPreview.Markers.Add(Marker);
		}
		OutPreview.Problems = Problems.Num();

		const auto PointAt = [&](int32 X, int32 Y) {
			return FVector(Request.OriginX + X * Request.CellSize, Request.OriginY + Y * Request.CellSize, Heights[Y * Columns + X].GetValue() * 100.0f);
		};
		const auto Join = [&](int32 X1, int32 Y1, int32 X2, int32 Y2, bool bBorder) {
			const int32 A = Y1 * Columns + X1;
			const int32 B = Y2 * Columns + X2;
			if (!Heights[A].IsSet() || !Heights[B].IsSet())
			{
				return;
			}
			FLine Line;
			Line.A = PointAt(X1, Y1);
			Line.B = PointAt(X2, Y2);
			Line.Color = Wrong.Contains(A) || Wrong.Contains(B) ? ProblemColor : GoodColor;
			Line.Thickness = bBorder ? 3.0f : 0.0f;
			OutPreview.Lines.Add(Line);
		};
		for (int32 Y = 0; Y <= Settings.Depth; ++Y)
		{
			for (int32 X = 0; X <= Settings.Width; ++X)
			{
				if (X < Settings.Width)
				{
					Join(X, Y, X + 1, Y, Y == 0 || Y == Settings.Depth);
				}
				if (Y < Settings.Depth)
				{
					Join(X, Y, X, Y + 1, X == 0 || X == Settings.Width);
				}
			}
		}

		// The cells: a cross where blocked and a diamond where there is ore, a little above the ground at the cell's corners
		for (int32 Y = 0; Y < Settings.Depth; ++Y)
		{
			for (int32 X = 0; X < Settings.Width; ++X)
			{
				const TOptional<float>& H00 = Heights[Y * Columns + X];
				const TOptional<float>& H10 = Heights[Y * Columns + X + 1];
				const TOptional<float>& H01 = Heights[(Y + 1) * Columns + X];
				const TOptional<float>& H11 = Heights[(Y + 1) * Columns + X + 1];
				if (!H00.IsSet() || !H10.IsSet() || !H01.IsSet() || !H11.IsSet())
				{
					continue;
				}
				const float Lift = 8.0f;
				const FVector Center(Request.OriginX + (X + 0.5f) * Request.CellSize, Request.OriginY + (Y + 0.5f) * Request.CellSize, (H00.GetValue() + H10.GetValue() + H01.GetValue() + H11.GetValue()) * 25.0f + Lift);
				if (Sampler.Blocked && Sampler.Blocked(X, Y) >= Settings.Threshold)
				{
					++OutPreview.Blocked;
					FLine One;
					One.A = PointAt(X, Y) + FVector(0.0, 0.0, Lift);
					One.B = PointAt(X + 1, Y + 1) + FVector(0.0, 0.0, Lift);
					One.Color = BlockedColor;
					One.Thickness = 2.0f;
					FLine Two = One;
					Two.A = PointAt(X + 1, Y) + FVector(0.0, 0.0, Lift);
					Two.B = PointAt(X, Y + 1) + FVector(0.0, 0.0, Lift);
					OutPreview.Lines.Add(One);
					OutPreview.Lines.Add(Two);
				}
				if (Sampler.Ore && Sampler.Ore(X, Y) >= Settings.Threshold)
				{
					++OutPreview.Ore;
					const float R = 0.25f * Request.CellSize;
					const FVector Corners[4] = {Center + FVector(R, 0.0, 0.0), Center + FVector(0.0, R, 0.0), Center + FVector(-R, 0.0, 0.0), Center + FVector(0.0, -R, 0.0)};
					for (int32 I = 0; I < 4; ++I)
					{
						FLine Line;
						Line.A = Corners[I];
						Line.B = Corners[(I + 1) % 4];
						Line.Color = OreColor;
						Line.Thickness = 2.0f;
						OutPreview.Lines.Add(Line);
					}
				}
			}
		}
	}

	FString Summarize(const FPreview& Preview, const DFSimBakeTerrain::FRequest& Request)
	{
		return FString::Printf(TEXT("%d x %d cells: %d blocked, %d with ore, %d points the bake would refuse"), Request.Settings.Width, Request.Settings.Depth, Preview.Blocked, Preview.Ore, Preview.Problems);
	}
} // namespace DFSimTerrainPreview

namespace
{
	// Draws the overlay into the open map twice a second, for as long as it is on
	class FPreviewDrawer : public FTickableEditorObject
	{
	public:
		virtual void Tick(float DeltaTime) override
		{
			Since += DeltaTime;
			if (Since < Period)
			{
				return;
			}
			Since = 0.0f;
			UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;
			if (World == nullptr)
			{
				return;
			}
			DFSimBakeTerrain::FRequest Request = GetDefault<UDFSimTerrainSettings>()->ToRequest();
			Request.bComposeLayers = false;
			// In a World Partition map the part under the map is held loaded while the preview is on, and made again when the map or the world changes
			if (!Loader.IsValid() || LoadedWorld != World || LoadedRequest.OriginX != Request.OriginX || LoadedRequest.OriginY != Request.OriginY || LoadedRequest.CellSize != Request.CellSize || LoadedRequest.Settings.Width != Request.Settings.Width || LoadedRequest.Settings.Depth != Request.Settings.Depth)
			{
				Loader = MakeUnique<DFSimBakeTerrain::FMapLoader>(*World, Request);
				LoadedWorld = World;
				LoadedRequest = Request;
			}
			DFSimTerrain::FBakeSampler Sampler;
			FString Error;
			if (!DFSimBakeTerrain::MakeSampler(*World, Request, Sampler, Error))
			{
				// Without the layers, the heights still show
				Request.BlockedLayer.Reset();
				Request.OreLayer.Reset();
				if (!DFSimBakeTerrain::MakeSampler(*World, Request, Sampler, Error))
				{
					if (Error != LastError)
					{
						LastError = Error;
						UE_LOG(LogDFSimTerrainPreview, Warning, TEXT("The terrain preview has nothing to show: %s"), *Error);
					}
					return;
				}
			}
			DFSimTerrainPreview::FPreview Preview;
			DFSimTerrainPreview::Build(Request, Sampler, Preview);
			const FString Summary = DFSimTerrainPreview::Summarize(Preview, Request);
			if (Summary != LastSummary)
			{
				LastSummary = Summary;
				LastError.Reset();
				UE_LOG(LogDFSimTerrainPreview, Log, TEXT("Terrain preview: %s"), *Summary);
			}
			for (const DFSimTerrainPreview::FLine& Line : Preview.Lines)
			{
				DrawDebugLine(World, Line.A, Line.B, Line.Color, false, Period + 0.1f, SDPG_World, Line.Thickness);
			}
			for (const DFSimTerrainPreview::FMarker& Marker : Preview.Markers)
			{
				DrawDebugPoint(World, Marker.Location, Marker.Size, Marker.Color, false, Period + 0.1f, SDPG_World);
			}
		}

		virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(FDFSimPreviewDrawer, STATGROUP_Tickables); }

	private:
		static constexpr float Period = 0.5f;
		float Since = Period;
		FString LastSummary;
		FString LastError;
		TUniquePtr<DFSimBakeTerrain::FMapLoader> Loader;
		TWeakObjectPtr<UWorld> LoadedWorld;
		DFSimBakeTerrain::FRequest LoadedRequest;
	};

	TUniquePtr<FPreviewDrawer> Drawer;
} // namespace

namespace DFSimTerrainPreview
{
	void SetOn(bool bOn)
	{
		if (bOn && !Drawer.IsValid())
		{
			Drawer = MakeUnique<FPreviewDrawer>();
		}
		else if (!bOn)
		{
			Drawer.Reset();
		}
	}

	bool IsOn()
	{
		return Drawer.IsValid();
	}
} // namespace DFSimTerrainPreview
