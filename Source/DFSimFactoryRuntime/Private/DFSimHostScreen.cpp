// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimHostScreen.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Input/Reply.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

#include "DFSimLog.h"

FDFSimHostModel::FDFSimHostModel(const FDFSimSessionParams& InTemplate)
	: Template(InTemplate)
	, Players(FMath::Clamp(InTemplate.PlayerCount, 1, 16))
	, Seed(InTemplate.Seed)
	, InputDelay(FMath::Clamp(InTemplate.InputDelay, 0, 30))
	, TickRate(FMath::Clamp(InTemplate.TickRate, 1, 120))
{
	Start = FMath::Clamp(InTemplate.PlayersToStart(), 1, Players);
	for (const int64 PackId : InTemplate.ContentPacks)
	{
		Chosen.Add(static_cast<uint64>(PackId));
	}
	Terrain = static_cast<uint64>(InTemplate.TerrainHash);
	Refresh();
}

void FDFSimHostModel::Refresh()
{
	DFSimContent::ListModPacks(Mods);
	DFSimContent::ListTerrains(Terrains);
}

const TArray<DFSimContent::FModInfo>& FDFSimHostModel::GetMods() const
{
	return Mods;
}

bool FDFSimHostModel::IsChosen(uint64 PackId) const
{
	return Chosen.Contains(PackId);
}

void FDFSimHostModel::SetChosen(uint64 PackId, bool bChosen)
{
	if (bChosen)
	{
		Chosen.Add(PackId);
	}
	else
	{
		Chosen.Remove(PackId);
	}
}

const TArray<DFSimContent::FTerrainInfo>& FDFSimHostModel::GetTerrains() const
{
	return Terrains;
}

uint64 FDFSimHostModel::GetTerrain() const
{
	return Terrain;
}

void FDFSimHostModel::SetTerrain(uint64 Hash)
{
	Terrain = Hash;
}

int32 FDFSimHostModel::GetPlayers() const
{
	return Players;
}

void FDFSimHostModel::SetPlayers(int32 InPlayers)
{
	// A game that waits for every seat goes on waiting for every seat
	const bool bAll = Start == Players;
	Players = FMath::Clamp(InPlayers, 1, 16);
	Start = bAll ? Players : FMath::Min(Start, Players);
}

int32 FDFSimHostModel::GetStart() const
{
	return Start;
}

void FDFSimHostModel::SetStart(int32 InStart)
{
	Start = FMath::Clamp(InStart, 1, Players);
}

int64 FDFSimHostModel::GetSeed() const
{
	return Seed;
}

void FDFSimHostModel::SetSeed(int64 InSeed)
{
	Seed = InSeed;
}

int32 FDFSimHostModel::GetInputDelay() const
{
	return InputDelay;
}

void FDFSimHostModel::SetInputDelay(int32 InInputDelay)
{
	InputDelay = FMath::Clamp(InInputDelay, 0, 30);
}

int32 FDFSimHostModel::GetTickRate() const
{
	return TickRate;
}

void FDFSimHostModel::SetTickRate(int32 InTickRate)
{
	TickRate = FMath::Clamp(InTickRate, 1, 120);
}

bool FDFSimHostModel::BuildParams(FDFSimSessionParams& OutParams, FString& OutError) const
{
	FDFSimSessionParams Params = Template;
	Params.PlayerCount = Players;
	Params.MinPlayers = Start;
	Params.Seed = Seed;
	Params.InputDelay = InputDelay;
	Params.TickRate = TickRate;
	// In ascending order of pack id, so that the list does not depend on the order of the choices
	TArray<uint64> PackIds = Chosen.Array();
	PackIds.Sort();
	if (!DFSimContent::SetUpSession(Params, PackIds, OutError, Terrain))
	{
		return false;
	}
	if (!Params.IsValid())
	{
		OutError = TEXT("The settings cannot run a game");
		return false;
	}
	OutParams = Params;
	return true;
}

namespace
{
	class SHostScreen : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHostScreen) : _Model(nullptr) {}
		SLATE_ARGUMENT(FDFSimHostModel*, Model)
		SLATE_EVENT(DFSimHostScreen::FOnHost, OnHost)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Model = InArgs._Model;
			OnHost = InArgs._OnHost;

			TSharedRef<SVerticalBox> Mods = SNew(SVerticalBox);
			for (const DFSimContent::FModInfo& Info : Model->GetMods())
			{
				const uint64 PackId = Info.PackId;
				const FString Label = FString::Printf(TEXT("%s  (%s)"), *Info.Name, *DFSimContent::PackIdToString(PackId));
				// clang-format off
				Mods->AddSlot().AutoHeight().Padding(0, 2)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([this, PackId]() { return Model->IsChosen(PackId) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this, PackId](ECheckBoxState State) { Model->SetChosen(PackId, State == ECheckBoxState::Checked); })
					[
						SNew(STextBlock).Text(FText::FromString(Label))
					]
				];
				// clang-format on
			}
			if (Model->GetMods().IsEmpty())
			{
				Mods->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("No mods are installed")))];
			}

			// The terrain: the one the seed makes, or a baked one, one of them chosen
			TSharedRef<SVerticalBox> Terrains = SNew(SVerticalBox);
			const auto AddTerrain = [this, &Terrains](uint64 Hash, const FString& Label) {
				// clang-format off
				Terrains->AddSlot().AutoHeight().Padding(0, 2)
				[
					SNew(SCheckBox)
					.Style(&FCoreStyle::Get().GetWidgetStyle<FCheckBoxStyle>("RadioButton"))
					.IsChecked_Lambda([this, Hash]() { return Model->GetTerrain() == Hash ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this, Hash](ECheckBoxState State) { if (State == ECheckBoxState::Checked) { Model->SetTerrain(Hash); } })
					[
						SNew(STextBlock).Text(FText::FromString(Label))
					]
				];
				// clang-format on
			};
			AddTerrain(0, TEXT("Made from the seed"));
			for (const DFSimContent::FTerrainInfo& Info : Model->GetTerrains())
			{
				AddTerrain(Info.Hash, FString::Printf(TEXT("%s  (%s)"), *Info.Name, *DFSimContent::PackIdToString(Info.Hash)));
			}

			// A labelled number box for each setting
			const auto Setting = [](const TCHAR* Label, TSharedRef<SWidget> Value) {
				// clang-format off
				return SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
					[
						SNew(SBox).WidthOverride(150.0f)
						[
							SNew(STextBlock).Text(FText::FromString(Label))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						Value
					];
				// clang-format on
			};
			const auto Number = [](int32 Min, int32 Max, TFunction<int32()> Get, TFunction<void(int32)> Set) -> TSharedRef<SWidget> {
				// clang-format off
				return SNew(SSpinBox<int32>)
					.MinValue(Min)
					.MaxValue(Max)
					.MinDesiredWidth(80.0f)
					.Value_Lambda([Get]() { return Get(); })
					.OnValueChanged_Lambda([Set](int32 Value) { Set(Value); });
				// clang-format on
			};
			FDFSimHostModel* M = Model;

			// clang-format off
			ChildSlot
			[
				SNew(SBorder)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f))
				[
					SNew(SBox).MinDesiredWidth(420.0f).Padding(24.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("Host a game")))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("Mods")))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 0, 12)
						[
							Mods
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("Terrain")))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 0, 12)
						[
							Terrains
						]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
							[
								Setting(TEXT("Seats"), Number(1, 16, [M]() { return M->GetPlayers(); }, [M](int32 Value) { M->SetPlayers(Value); }))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
							[
								Setting(TEXT("Players to start"), Number(1, 16, [M]() { return M->GetStart(); }, [M](int32 Value) { M->SetStart(Value); }))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
							[
								Setting(TEXT("Input delay (ticks)"), Number(0, 30, [M]() { return M->GetInputDelay(); }, [M](int32 Value) { M->SetInputDelay(Value); }))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
							[
								Setting(TEXT("Tick rate (a second)"), Number(1, 120, [M]() { return M->GetTickRate(); }, [M](int32 Value) { M->SetTickRate(Value); }))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
							[
								Setting(TEXT("Seed"),
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth()
									[
										SNew(SSpinBox<int32>)
										.MinValue(0)
										.MaxValue(MAX_int32)
										.MinDesiredWidth(110.0f)
										.Value_Lambda([M]() { return static_cast<int32>(M->GetSeed()); })
										.OnValueChanged_Lambda([M](int32 Value) { M->SetSeed(Value); })
									]
									+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)
									[
										SNew(SButton)
										.Text(FText::FromString(TEXT("Random")))
										.OnClicked_Lambda([M]() { M->SetSeed(FMath::RandRange(0, MAX_int32)); return FReply::Handled(); })
									])
							]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
						[
							SNew(STextBlock)
							.ColorAndOpacity(FLinearColor(1.0f, 0.4f, 0.3f))
							.Text_Lambda([this]() { return FText::FromString(Error); })
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SButton)
							.Text(FText::FromString(TEXT("Host")))
							.OnClicked_Lambda([this]() { return Host(); })
						]
					]
				]
			];
			// clang-format on
		}

	private:
		FReply Host()
		{
			FDFSimSessionParams Params;
			if (!Model->BuildParams(Params, Error))
			{
				UE_LOG(LogDFSim, Error, TEXT("The host screen: %s"), *Error);
				return FReply::Handled();
			}
			Error.Reset();
			OnHost.ExecuteIfBound(Params);
			return FReply::Handled();
		}

		FDFSimHostModel* Model = nullptr;
		DFSimHostScreen::FOnHost OnHost;
		FString Error;
	};

	TSharedPtr<FDFSimHostModel> GModel;
	TSharedPtr<SWidget> GWidget;
} // namespace

namespace DFSimHostScreen
{
	bool Show(UWorld& World, const FDFSimSessionParams& Template, FOnHost OnHost)
	{
		if (GEngine == nullptr || GEngine->GameViewport == nullptr)
		{
			return false;
		}
		Hide();
		GModel = MakeShared<FDFSimHostModel>(Template);
		GWidget = SNew(SHostScreen).Model(GModel.Get()).OnHost(FOnHost::CreateLambda([OnHost](const FDFSimSessionParams& Params) {
			Hide();
			OnHost.ExecuteIfBound(Params);
		}));
		GEngine->GameViewport->AddViewportWidgetContent(GWidget.ToSharedRef(), 100);
		if (APlayerController* Controller = World.GetFirstPlayerController())
		{
			Controller->SetShowMouseCursor(true);
		}
		return true;
	}

	void Hide()
	{
		if (GWidget.IsValid() && GEngine != nullptr && GEngine->GameViewport != nullptr)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(GWidget.ToSharedRef());
		}
		GWidget.Reset();
		GModel.Reset();
	}

	bool IsShown()
	{
		return GWidget.IsValid();
	}
} // namespace DFSimHostScreen
