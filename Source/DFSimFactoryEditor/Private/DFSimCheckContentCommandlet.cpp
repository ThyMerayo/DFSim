// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimCheckContentCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/DataValidation.h"
#include "Misc/Parse.h"

#include "DFSimContentAssets.h"
#include "DFSimContentRegistry.h"

DEFINE_LOG_CATEGORY_STATIC(LogDFSimCheckContent, Log, All);

int32 UDFSimCheckContentCommandlet::Main(const FString& Params)
{
	FString Path;
	FParse::Value(*Params, TEXT("Path="), Path);

	IAssetRegistry& Registry = FAssetRegistryModule::GetRegistry();
	Registry.SearchAllAssets(true);

	TArray<FAssetData> Assets;
	for (const UClass* Class : { UDFSimItemDef::StaticClass(), UDFSimRecipeDef::StaticClass(), UDFSimStructureDef::StaticClass(), UDFSimContentPack::StaticClass() })
	{
		TArray<FAssetData> OfClass;
		Registry.GetAssetsByClass(Class->GetClassPathName(), OfClass);
		Assets.Append(OfClass);
	}

	int32 Checked = 0;
	int32 Invalid = 0;
	TSet<FString> Registries;
	for (const FAssetData& Data : Assets)
	{
		if (!Path.IsEmpty() && !Data.PackageName.ToString().StartsWith(Path))
		{
			continue;
		}
		const UObject* Asset = Data.GetAsset();
		if (Asset == nullptr)
		{
			UE_LOG(LogDFSimCheckContent, Error, TEXT("%s could not be loaded"), *Data.GetObjectPathString());
			++Invalid;
			continue;
		}
		++Checked;
		FString RegistryPath;
		if (Asset->IsA<UDFSimContentPack>() && FDFSimRegistry::FindFor(*Asset, RegistryPath))
		{
			Registries.Add(RegistryPath);
		}
		FDataValidationContext Context;
		if (Asset->IsDataValid(Context) == EDataValidationResult::Invalid)
		{
			++Invalid;
			for (const FDataValidationContext::FIssue& Issue : Context.GetIssues())
			{
				if (Issue.Severity == EMessageSeverity::Error)
				{
					UE_LOG(LogDFSimCheckContent, Error, TEXT("%s: %s"), *Data.GetObjectPathString(), *Issue.Message.ToString());
				}
			}
		}
	}

	// The registries of the packs checked: an entry that no asset has is an asset deleted without giving up its id, which only warns, as nothing is wrong with the
	// content as it is
	int32 Unused = 0;
	for (const FString& RegistryPath : Registries)
	{
		TArray<FName> Items;
		TArray<FName> Structures;
		FString Error;
		if (!FDFSimRegistry::FindUnused(RegistryPath, Items, Structures, Error))
		{
			UE_LOG(LogDFSimCheckContent, Error, TEXT("%s: %s"), *RegistryPath, *Error);
			++Invalid;
			continue;
		}
		for (const FName Name : Items)
		{
			UE_LOG(LogDFSimCheckContent, Warning, TEXT("%s: the item %s has an id and no asset: if it was deleted for good, move its id to retiredItems"), *RegistryPath, *Name.ToString());
		}
		for (const FName Name : Structures)
		{
			UE_LOG(LogDFSimCheckContent, Warning, TEXT("%s: the structure %s has an id and no asset: if it was deleted for good, move its id to retiredStructures"), *RegistryPath, *Name.ToString());
		}
		Unused += Items.Num() + Structures.Num();
	}
	UE_LOG(LogDFSimCheckContent, Display, TEXT("Checked %d content assets, %d invalid, %d registry entries with no asset"), Checked, Invalid, Unused);
	return Invalid == 0 ? 0 : 1;
}
