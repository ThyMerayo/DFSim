// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimContentAssets.h"

#include "UObject/AssetRegistryTagsContext.h"

#include "DFSimContentSession.h"

const FName UDFSimContentPack::PackIdTag(TEXT("DFSimPackId"));

void UDFSimContentPack::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);
	Context.AddTag(UObject::FAssetRegistryTag(PackIdTag, DFSimContent::PackIdToString(PackId), UObject::FAssetRegistryTag::TT_Hidden));
}

#if WITH_EDITOR

#include "Misc/DataValidation.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/Package.h"

#include "DFSimContentCompiler.h"
#include "DFSimContentRegistry.h"
#include "DFSimLog.h"

namespace
{
	// The reason an asset's id is not the registry's, or an empty string. An asset that is not saved anywhere (a transient one, as the tests make) has no registry.
	template <typename TCheck> FString CheckAgainstRegistry(const UObject& Asset, TCheck Check)
	{
		if (Asset.GetOutermost() == GetTransientPackage())
		{
			return FString();
		}
		FString Path;
		if (!FDFSimRegistry::FindFor(Asset, Path))
		{
			return FString::Printf(TEXT("%s: there is no Registry.json in its folder or above it"), *Asset.GetPathName());
		}
		FDFSimRegistry Registry;
		FString Error;
		if (!Registry.Load(Path, Error))
		{
			return Error;
		}
		return Check(Registry);
	}

	// The registry that governs an asset, loaded; false with the reason when it has none
	bool LoadRegistryFor(const UObject& Asset, FString& OutPath, FDFSimRegistry& OutRegistry, FString& OutError)
	{
		if (Asset.GetOutermost() == GetTransientPackage())
		{
			OutError = FString::Printf(TEXT("%s is not saved in a folder, so it has no registry"), *Asset.GetName());
			return false;
		}
		if (!FDFSimRegistry::FindFor(Asset, OutPath))
		{
			OutError = FString::Printf(
				TEXT("there is no Registry.json in the folder of %s or above it: make one by making a content pack there (it holds { \"pack\": \"<16 hex digits>\", \"items\": {}, \"structures\": {}, "
					 "\"retiredItems\": [], \"retiredStructures\": [] })"),
				*Asset.GetPathName());
			return false;
		}
		return OutRegistry.Load(OutPath, OutError);
	}

	// What AssignId and ReleaseId do for an item or a structure: Entries picks the names of the kind out of the registry, Add and Retire its two changes
	template <typename TAsset, typename TEntries, typename TAdd> bool Assign(TAsset& Asset, TEntries Entries, TAdd Add, FString& OutError)
	{
		FString Path;
		FDFSimRegistry Registry;
		if (!LoadRegistryFor(Asset, Path, Registry, OutError))
		{
			return false;
		}
		if (const int32* Given = (Registry.*Entries).Find(Asset.GetFName()))
		{
			// The name is in the registry already: the asset takes its id
			if (Asset.Id != *Given)
			{
				Asset.Modify();
				Asset.Id = *Given;
			}
			return true;
		}
		const int32 Id = (Registry.*Add)(Asset.GetFName(), OutError);
		if (Id == 0 || !Registry.Save(Path, OutError))
		{
			return false;
		}
		Asset.Modify();
		Asset.Id = Id;
		return true;
	}

	template <typename TAsset, typename TRetire> bool Release(TAsset& Asset, TRetire Retire, FString& OutError)
	{
		FString Path;
		FDFSimRegistry Registry;
		if (!LoadRegistryFor(Asset, Path, Registry, OutError) || (Registry.*Retire)(Asset.GetFName(), OutError) == 0 || !Registry.Save(Path, OutError))
		{
			return false;
		}
		Asset.Modify();
		Asset.Id = 0;
		return true;
	}

	// What a button does with the result: the log says what happened, and a refusal is shown to the designer
	void Tell(const UObject& Asset, const TCHAR* Did, bool bDone, const FString& Error)
	{
		if (bDone)
		{
			UE_LOG(LogDFSim, Display, TEXT("%s: %s"), *Asset.GetName(), Did);
			return;
		}
		UE_LOG(LogDFSim, Error, TEXT("%s: %s"), *Asset.GetName(), *Error);
		FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(FString::Printf(TEXT("%s: %s"), *Asset.GetName(), *Error)));
	}

	// A copy of an item or a structure is another one: it has no id of the original's, since the registry gives one to each name. A copy that is not saved
	// anywhere (as the tests make) keeps what it was given
	template <typename TAsset> void GiveCopyItsOwnId(TAsset& Copy, EDuplicateMode::Type DuplicateMode)
	{
		if (DuplicateMode != EDuplicateMode::Normal || Copy.GetOutermost() == GetTransientPackage())
		{
			return;
		}
		Copy.Id = 0;
		FString Error;
		if (Copy.AssignId(Error))
		{
			UE_LOG(LogDFSim, Display, TEXT("%s is a copy and has its own id, %d"), *Copy.GetName(), Copy.Id);
		}
		else
		{
			UE_LOG(LogDFSim, Error, TEXT("%s is a copy and has no id (%s): give it one with Give Id"), *Copy.GetName(), *Error);
		}
	}

	// Cooking checks an asset as saving it in the editor does, and says what is wrong as an error in the log, once for each asset
	template <typename TAsset> void CheckForCook(const TAsset& Asset, const FObjectPreSaveContext& SaveContext)
	{
		if (!SaveContext.IsCooking())
		{
			return;
		}
		FDataValidationContext Context;
		if (Asset.IsDataValid(Context) == EDataValidationResult::Invalid)
		{
			for (const FDataValidationContext::FIssue& Issue : Context.GetIssues())
			{
				if (Issue.Severity == EMessageSeverity::Error)
				{
					UE_LOG(LogDFSim, Error, TEXT("Content is not valid, %s: %s"), *Asset.GetPathName(), *Issue.Message.ToString());
				}
			}
		}
	}

	EDataValidationResult Report(FDataValidationContext& Context, EDataValidationResult Inherited, const FString& Error)
	{
		if (!Error.IsEmpty())
		{
			Context.AddError(FText::FromString(Error));
			return EDataValidationResult::Invalid;
		}
		return Inherited == EDataValidationResult::NotValidated ? EDataValidationResult::Valid : Inherited;
	}
} // namespace

EDataValidationResult UDFSimItemDef::IsDataValid(FDataValidationContext& Context) const
{
	FString Error = DFSimContent::CheckItem(*this);
	if (Error.IsEmpty())
	{
		Error = CheckAgainstRegistry(*this, [this](const FDFSimRegistry& Registry) { return Registry.CheckItem(GetFName(), Id); });
	}
	return Report(Context, Super::IsDataValid(Context), Error);
}

void UDFSimItemDef::PreSave(FObjectPreSaveContext SaveContext)
{
	Super::PreSave(SaveContext);
	CheckForCook(*this, SaveContext);
}

void UDFSimItemDef::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);
	GiveCopyItsOwnId(*this, DuplicateMode);
}

bool UDFSimItemDef::AssignId(FString& OutError)
{
	return Assign(*this, &FDFSimRegistry::Items, &FDFSimRegistry::AddItem, OutError);
}

bool UDFSimItemDef::ReleaseId(FString& OutError)
{
	return Release(*this, &FDFSimRegistry::RetireItem, OutError);
}

void UDFSimItemDef::GiveId()
{
	FString Error;
	const bool bDone = AssignId(Error);
	Tell(*this, *FString::Printf(TEXT("has id %d"), Id), bDone, Error);
}

void UDFSimItemDef::RetireId()
{
	FString Error;
	const bool bDone = ReleaseId(Error);
	Tell(*this, TEXT("its id is retired for good, and the asset has none: delete it, or give it a new one"), bDone, Error);
}

EDataValidationResult UDFSimRecipeDef::IsDataValid(FDataValidationContext& Context) const
{
	return Report(Context, Super::IsDataValid(Context), DFSimContent::CheckRecipe(*this));
}

void UDFSimRecipeDef::PreSave(FObjectPreSaveContext SaveContext)
{
	Super::PreSave(SaveContext);
	CheckForCook(*this, SaveContext);
}

EDataValidationResult UDFSimStructureDef::IsDataValid(FDataValidationContext& Context) const
{
	FString Error = DFSimContent::CheckStructure(*this);
	if (Error.IsEmpty())
	{
		Error = CheckAgainstRegistry(*this, [this](const FDFSimRegistry& Registry) { return Registry.CheckStructure(GetFName(), Id); });
	}
	return Report(Context, Super::IsDataValid(Context), Error);
}

void UDFSimStructureDef::PreSave(FObjectPreSaveContext SaveContext)
{
	Super::PreSave(SaveContext);
	CheckForCook(*this, SaveContext);
}

void UDFSimStructureDef::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);
	GiveCopyItsOwnId(*this, DuplicateMode);
}

bool UDFSimStructureDef::AssignId(FString& OutError)
{
	return Assign(*this, &FDFSimRegistry::Structures, &FDFSimRegistry::AddStructure, OutError);
}

bool UDFSimStructureDef::ReleaseId(FString& OutError)
{
	return Release(*this, &FDFSimRegistry::RetireStructure, OutError);
}

void UDFSimStructureDef::GiveId()
{
	FString Error;
	const bool bDone = AssignId(Error);
	Tell(*this, *FString::Printf(TEXT("has id %d"), Id), bDone, Error);
}

void UDFSimStructureDef::RetireId()
{
	FString Error;
	const bool bDone = ReleaseId(Error);
	Tell(*this, TEXT("its id is retired for good, and the asset has none: delete it, or give it a new one"), bDone, Error);
}

EDataValidationResult UDFSimContentPack::IsDataValid(FDataValidationContext& Context) const
{
	DFSim::FContent Content;
	FString Error;
	// A mod is compiled with the base game, which every session has and whose items its recipes may use
	TArray<const UDFSimContentPack*> Packs;
	if (PackId != 0)
	{
		const UDFSimContentPack* Base = LoadObject<UDFSimContentPack>(nullptr, DFSimContent::BasePackPath);
		if (Base != nullptr && Base != this)
		{
			Packs.Add(Base);
		}
	}
	Packs.Add(this);
	(void)DFSimContent::Compile(Packs, Content, Error);
	if (Error.IsEmpty())
	{
		// The pack has the pack id of its registry, and so does every item and structure in it: one found in another pack's folder would take that pack's ids
		Error = CheckAgainstRegistry(*this, [this](const FDFSimRegistry& Registry) {
			return Registry.Pack == PackId ? FString() : FString::Printf(TEXT("%s: the pack id is %016llx but its registry has %016llx"), *GetPathName(), PackId, Registry.Pack);
		});
	}
	const auto CheckMember = [this, &Error](const UObject* Member) {
		if (Error.IsEmpty() && Member != nullptr)
		{
			Error = CheckAgainstRegistry(*Member, [this, Member](const FDFSimRegistry& Registry) {
				return Registry.Pack == PackId ? FString() : FString::Printf(TEXT("%s is in the registry of the pack %016llx, not of %s"), *Member->GetPathName(), Registry.Pack, *GetName());
			});
		}
	};
	for (const TObjectPtr<UDFSimItemDef>& Item : Items)
	{
		CheckMember(Item);
	}
	for (const TObjectPtr<UDFSimStructureDef>& Structure : Structures)
	{
		CheckMember(Structure);
	}
	return Report(Context, Super::IsDataValid(Context), Error);
}

bool UDFSimContentPack::AssignPackId(FString& OutError)
{
	if (GetOutermost() == GetTransientPackage())
	{
		OutError = FString::Printf(TEXT("%s is not saved in a folder, so it has no registry"), *GetName());
		return false;
	}
	FString Path;
	if (!FDFSimRegistry::FindFor(*this, Path) && !FDFSimRegistry::CreateFor(GetOutermost()->GetName(), Path, OutError))
	{
		return false;
	}
	FDFSimRegistry Registry;
	if (!Registry.Load(Path, OutError))
	{
		return false;
	}
	if (PackId != Registry.Pack)
	{
		Modify();
		PackId = Registry.Pack;
	}
	return true;
}

void UDFSimContentPack::GivePackId()
{
	FString Error;
	const bool bDone = AssignPackId(Error);
	Tell(*this, *FString::Printf(TEXT("has the pack id %016llx"), PackId), bDone, Error);
}

void UDFSimContentPack::PreSave(FObjectPreSaveContext SaveContext)
{
	Super::PreSave(SaveContext);
	CheckForCook(*this, SaveContext);
}

#endif
