// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimCheckContentCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/DataValidation.h"
#include "Misc/Parse.h"

#include "DFSimContentAssets.h"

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
	UE_LOG(LogDFSimCheckContent, Display, TEXT("Checked %d content assets, %d invalid"), Checked, Invalid);
	return Invalid == 0 ? 0 : 1;
}
