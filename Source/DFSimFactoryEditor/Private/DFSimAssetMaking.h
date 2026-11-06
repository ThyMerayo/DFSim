// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "AssetRegistry/AssetRegistryModule.h"
#include "CoreMinimal.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

// What the commandlets that make assets (the base game's and the sample mod's) have in common
namespace DFSimAssetMaking
{
	// The asset with that name in a package, loaded if it exists and made if not
	template <typename T> T* Make(const FString& PackageName, const FString& Name)
	{
		if (T* Existing = LoadObject<T>(nullptr, *FString::Printf(TEXT("%s.%s"), *PackageName, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Existing;
		}
		UPackage* Package = CreatePackage(*PackageName);
		T* Asset = NewObject<T>(Package, FName(*Name), RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Asset);
		return Asset;
	}

	// Saves the package of an asset. False, with the file in OutError, when it cannot
	inline bool Save(UObject* Asset, FString& OutError)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Package, Asset, *File, Args))
		{
			OutError = FString::Printf(TEXT("%s could not be saved"), *File);
			return false;
		}
		return true;
	}
} // namespace DFSimAssetMaking
