// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimHostScreen.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Input/Reply.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

#include "DFSimLog.h"

FDFSimHostModel::FDFSimHostModel(const FDFSimSessionParams& InTemplate) : Template(InTemplate), Players(FMath::Clamp(InTemplate.PlayerCount, 1, 16))
{
	for (const int64 PackId : InTemplate.ContentPacks)
	{
		Chosen.Add(static_cast<uint64>(PackId));
	}
	Refresh();
}

void FDFSimHostModel::Refresh()
{
	DFSimContent::ListModPacks(Mods);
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

int32 FDFSimHostModel::GetPlayers() const
{
	return Players;
}

void FDFSimHostModel::SetPlayers(int32 InPlayers)
{
	Players = FMath::Clamp(InPlayers, 1, 16);
}

bool FDFSimHostModel::BuildParams(FDFSimSessionParams& OutParams, FString& OutError) const
{
	FDFSimSessionParams Params = Template;
	Params.PlayerCount = Players;
	Params.MinPlayers = FMath::Clamp(Template.MinPlayers, 1, Players);
	// In ascending order of pack id, so that the list does not depend on the order of the choices
	TArray<uint64> PackIds = Chosen.Array();
	PackIds.Sort();
	if (!DFSimContent::SetUpSession(Params, PackIds, OutError))
	{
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
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("Seats")))
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SSpinBox<int32>)
								.MinValue(1)
								.MaxValue(16)
								.MinDesiredWidth(60.0f)
								.Value_Lambda([this]() { return Model->GetPlayers(); })
								.OnValueChanged_Lambda([this](int32 Value) { Model->SetPlayers(Value); })
							]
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
