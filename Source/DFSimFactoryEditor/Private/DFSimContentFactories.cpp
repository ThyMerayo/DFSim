// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimContentFactories.h"

#include "Misc/MessageDialog.h"

#include "DFSimContentAssets.h"
#include "DFSimLog.h"

namespace
{
	// Makes an asset of a class of content and, when it has an id, gives it one. Nothing is made when the registry refuses, so there is no asset with no id.
	template <typename TAsset, bool bHasId> UObject* MakeAsset(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags)
	{
		TAsset* Asset = NewObject<TAsset>(Parent, Class, Name, Flags);
		if constexpr (bHasId)
		{
			FString Error;
			if (!Asset->AssignId(Error))
			{
				UE_LOG(LogDFSim, Error, TEXT("%s was not made: %s"), *Name.ToString(), *Error);
				FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(FString::Printf(TEXT("%s was not made: %s"), *Name.ToString(), *Error)));
				Asset->MarkAsGarbage();
				return nullptr;
			}
		}
		return Asset;
	}
} // namespace

UDFSimItemFactory::UDFSimItemFactory()
{
	SupportedClass = UDFSimItemDef::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* UDFSimItemFactory::FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	return MakeAsset<UDFSimItemDef, true>(Class, Parent, Name, Flags);
}

UDFSimStructureFactory::UDFSimStructureFactory()
{
	SupportedClass = UDFSimStructureDef::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* UDFSimStructureFactory::FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	return MakeAsset<UDFSimStructureDef, true>(Class, Parent, Name, Flags);
}

UDFSimRecipeFactory::UDFSimRecipeFactory()
{
	SupportedClass = UDFSimRecipeDef::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* UDFSimRecipeFactory::FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	return MakeAsset<UDFSimRecipeDef, false>(Class, Parent, Name, Flags);
}

UDFSimContentPackFactory::UDFSimContentPackFactory()
{
	SupportedClass = UDFSimContentPack::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* UDFSimContentPackFactory::FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	// A pack takes the pack id of its folder's registry, and a folder with none gets one with a new random pack id
	UDFSimContentPack* Pack = NewObject<UDFSimContentPack>(Parent, Class, Name, Flags);
	FString Error;
	if (!Pack->AssignPackId(Error))
	{
		UE_LOG(LogDFSim, Error, TEXT("%s was not made: %s"), *Name.ToString(), *Error);
		FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(FString::Printf(TEXT("%s was not made: %s"), *Name.ToString(), *Error)));
		Pack->MarkAsGarbage();
		return nullptr;
	}
	return Pack;
}
