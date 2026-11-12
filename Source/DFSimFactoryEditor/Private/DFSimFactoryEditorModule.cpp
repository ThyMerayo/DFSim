// Copyright Diego Merayo Merayo. All Rights Reserved

#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"

#include "DFSimContentAssets.h"
#include "DFSimStackDetails.h"
#include "DFSimTerrainMenu.h"

class FDFSimFactoryEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FPropertyEditorModule& Properties = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
		const FOnGetDetailCustomizationInstance Make = FOnGetDetailCustomizationInstance::CreateStatic(&FDFSimStackDetails::MakeInstance);
		Properties.RegisterCustomClassLayout(UDFSimStructureDef::StaticClass()->GetFName(), Make);
		Properties.RegisterCustomClassLayout(UDFSimRecipeDef::StaticClass()->GetFName(), Make);
		DFSimTerrainMenu::Register();
	}

	virtual void ShutdownModule() override
	{
		DFSimTerrainMenu::Unregister();
		if (FPropertyEditorModule* Properties = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
		{
			Properties->UnregisterCustomClassLayout(UDFSimStructureDef::StaticClass()->GetFName());
			Properties->UnregisterCustomClassLayout(UDFSimRecipeDef::StaticClass()->GetFName());
		}
	}
};

IMPLEMENT_MODULE(FDFSimFactoryEditorModule, DFSimFactoryEditor)
