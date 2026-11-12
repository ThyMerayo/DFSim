// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimTerrainMenu.h"

#include "Editor.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Landscape.h"
#include "ScopedTransaction.h"
#include "ToolMenus.h"
#include "Widgets/Notifications/SNotificationList.h"

#include "DFSimLandscapeTools.h"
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

	void CreateLandscape()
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
				FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&CreateLandscape)));
		}));
	}

	void Unregister()
	{
		if (UToolMenus::IsToolMenuUIEnabled())
		{
			UToolMenus::UnRegisterStartupCallback(UE_MODULE_NAME);
			UToolMenus::UnregisterOwner(UE_MODULE_NAME);
		}
	}
} // namespace DFSimTerrainMenu
