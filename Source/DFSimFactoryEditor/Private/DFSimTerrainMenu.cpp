// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimTerrainMenu.h"

#include "Editor.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Landscape.h"
#include "ScopedTransaction.h"
#include "ToolMenus.h"
#include "Widgets/Notifications/SNotificationList.h"

#include "DFSimAssetMaking.h"
#include "DFSimBakeTerrainCommandlet.h"
#include "DFSimLandscapeTools.h"
#include "DFSimTerrainPreview.h"
#include "DFSimTerrainSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogDFSimTerrainTools, Log, All);

namespace
{
	void Notify(const FText& Message, bool bSuccess)
	{
		FNotificationInfo Info(Message);
		Info.ExpireDuration = 6.0f;
		Info.bFireAndForget = true;
		TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info);
		if (Item.IsValid())
		{
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
		UE_LOG(LogDFSimTerrainTools, Log, TEXT("%s"), *Message.ToString());
	}

	UWorld* OpenWorld()
	{
		UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (World == nullptr)
		{
			Notify(FText::FromString(TEXT("DFSim: there is no map open")), false);
		}
		return World;
	}

	// The bake of the settings, without its layers (the height tools do not use them)
	DFSimBakeTerrain::FRequest HeightRequest()
	{
		DFSimBakeTerrain::FRequest Request = GetDefault<UDFSimTerrainSettings>()->ToRequest();
		Request.BlockedLayer.Reset();
		Request.OreLayer.Reset();
		return Request;
	}

	void RunCheckHeights()
	{
		UWorld* World = OpenWorld();
		if (World == nullptr)
		{
			return;
		}
		const DFSimBakeTerrain::FRequest Request = HeightRequest();
		const DFSimBakeTerrain::FMapLoader Loader(*World, Request);
		TArray<DFSimTerrain::FHeightProblem> Problems;
		FString Error;
		if (!DFSimLandscapeTools::CheckHeights(*World, Request, Problems, Error))
		{
			Notify(FText::FromString(FString::Printf(TEXT("DFSim: the heights could not be checked: %s"), *Error)), false);
			return;
		}
		if (Problems.IsEmpty())
		{
			Notify(FText::FromString(FString::Printf(TEXT("DFSim: all %d x %d points of the map are on whole levels, the bake takes them"), Request.Settings.Width + 1, Request.Settings.Depth + 1)), true);
			return;
		}
		for (const DFSimTerrain::FHeightProblem& Problem : Problems)
		{
			UE_LOG(LogDFSimTerrainTools, Warning, TEXT("%s"), *DFSimTerrain::Describe(Problem, Request.Settings));
		}
		Notify(FText::FromString(FString::Printf(TEXT("DFSim: %d points the bake would refuse, the first is %s (all are in the Output Log); Snap Terrain Heights moves them to whole levels"), Problems.Num(), *DFSimTerrain::Describe(Problems[0], Request.Settings))), false);
	}

	void RunSnapHeights()
	{
		UWorld* World = OpenWorld();
		if (World == nullptr)
		{
			return;
		}
		int32 Moved = 0;
		FString Error;
		const DFSimBakeTerrain::FRequest Request = HeightRequest();
		const DFSimBakeTerrain::FMapLoader Loader(*World, Request);
		if (!DFSimLandscapeTools::SnapHeights(*World, Request, Moved, Error))
		{
			Notify(FText::FromString(FString::Printf(TEXT("DFSim: nothing was snapped: %s"), *Error)), false);
			return;
		}
		Notify(FText::FromString(Moved == 0 ? FString(TEXT("DFSim: every point was already on a whole level")) : FString::Printf(TEXT("DFSim: moved %d points of the Landscape to whole levels; save the map to keep them"), Moved)), true);
	}

	void RunBake()
	{
		UWorld* World = OpenWorld();
		if (World == nullptr)
		{
			return;
		}
		const UDFSimTerrainSettings& Settings = *GetDefault<UDFSimTerrainSettings>();
		UDFSimTerrainAsset* Asset = nullptr;
		FString Error;
		const DFSimBakeTerrain::FMapLoader Loader(*World, Settings.ToRequest());
		if (!DFSimBakeTerrain::BakeToAsset(*World, Settings.ToRequest(), Settings.TerrainAsset, Asset, Error) || !DFSimAssetMaking::Save(Asset, Error))
		{
			Notify(FText::FromString(FString::Printf(TEXT("DFSim: the terrain was not baked: %s"), *Error)), false);
			return;
		}
		Notify(FText::FromString(FString::Printf(TEXT("DFSim: baked %d x %d cells into %s, hash %s"), Asset->Width, Asset->Depth, *Settings.TerrainAsset, *Asset->Hash)), true);
	}

	void RunCreateLandscape()
	{
		UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (World == nullptr)
		{
			Notify(FText::FromString(TEXT("DFSim: there is no map open")), false);
			return;
		}
		const UDFSimTerrainSettings& Settings = *GetDefault<UDFSimTerrainSettings>();
		DFSimLandscapeTools::FCreateRequest Request;
		Request.Width = Settings.Width;
		Request.Depth = Settings.Depth;
		Request.OriginX = static_cast<float>(Settings.Origin.X);
		Request.OriginY = static_cast<float>(Settings.Origin.Y);
		Request.CellSize = Settings.CellSize;
		Request.ZeroLevel = Settings.ZeroLevel;
		Request.BlockedLayer = Settings.BlockedLayer;
		Request.OreLayer = Settings.OreLayer;
		Request.LayerFolder = Settings.LayerFolder.Path;
		FString Error;
		const FScopedTransaction Transaction(FText::FromString(TEXT("DFSim: Create Terrain Landscape")));
		ALandscape* Landscape = DFSimLandscapeTools::CreateLandscape(*World, Request, Error);
		if (Landscape == nullptr)
		{
			Notify(FText::FromString(FString::Printf(TEXT("DFSim: no Landscape was made: %s"), *Error)), false);
			return;
		}
		Notify(FText::FromString(FString::Printf(TEXT("DFSim: made a Landscape for %d x %d cells, flat at level 0, with the layers %s and %s"), Request.Width, Request.Depth, *Request.BlockedLayer, *Request.OreLayer)), true);
	}
} // namespace

namespace DFSimTerrainMenu
{
	void Register()
	{
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateLambda([] {
			FToolMenuOwnerScoped Owner(UE_MODULE_NAME);
			UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
			FToolMenuSection& Section = Menu->FindOrAddSection("DFSim", FText::FromString(TEXT("DFSim")));
			Section.AddMenuEntry("DFSimCreateLandscape", FText::FromString(TEXT("Create Terrain Landscape")),
				FText::FromString(TEXT("Makes a Landscape for the map in Project Settings > DFSim Terrain, flat at level 0, with the Blocked and Ore layers, in the open map")),
				FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunCreateLandscape)));
			Section.AddMenuEntry("DFSimBakeTerrain", FText::FromString(TEXT("Bake Terrain")),
				FText::FromString(TEXT("Bakes the Landscape of the open map into the terrain asset of Project Settings > DFSim Terrain, as the DFSimBakeTerrain commandlet does, and saves it (not the map)")),
				FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunBake)));
			Section.AddMenuEntry("DFSimTerrainPreview", FText::FromString(TEXT("Show Terrain Preview")),
				FText::FromString(TEXT("Draws in the viewports what the bake will read: the lattice of the map at its heights, blocked cells (red crosses), ore (yellow diamonds) and the points the bake would refuse (orange lines, red markers)")),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([] { DFSimTerrainPreview::SetOn(!DFSimTerrainPreview::IsOn()); }), FCanExecuteAction(), FGetActionCheckState::CreateLambda([] { return DFSimTerrainPreview::IsOn() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })),
				EUserInterfaceActionType::ToggleButton);
			Section.AddMenuEntry("DFSimCheckHeights", FText::FromString(TEXT("Check Terrain Heights")),
				FText::FromString(TEXT("Lists the points of the map the bake would refuse for their height (not a whole level, under level 0, at the build height, off the Landscape)")),
				FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunCheckHeights)));
			Section.AddMenuEntry("DFSimSnapHeights", FText::FromString(TEXT("Snap Terrain Heights")),
				FText::FromString(TEXT("Moves the points of the map the bake would refuse to the nearest whole level in the heightmap of the Landscape")),
				FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunSnapHeights)));
		}));
	}

	void Unregister()
	{
		DFSimTerrainPreview::SetOn(false);
		if (UToolMenus::IsToolMenuUIEnabled())
		{
			UToolMenus::UnRegisterStartupCallback(UE_MODULE_NAME);
			UToolMenus::UnregisterOwner(UE_MODULE_NAME);
		}
	}
} // namespace DFSimTerrainMenu
