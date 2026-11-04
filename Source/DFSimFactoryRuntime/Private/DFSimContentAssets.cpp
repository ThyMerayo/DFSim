// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimContentAssets.h"

#if WITH_EDITOR

#include "Misc/DataValidation.h"
#include "UObject/Package.h"

#include "DFSimContentCompiler.h"
#include "DFSimContentRegistry.h"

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

EDataValidationResult UDFSimRecipeDef::IsDataValid(FDataValidationContext& Context) const
{
	return Report(Context, Super::IsDataValid(Context), DFSimContent::CheckRecipe(*this));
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

EDataValidationResult UDFSimContentPack::IsDataValid(FDataValidationContext& Context) const
{
	DFSim::FContent Content;
	FString Error;
	(void)DFSimContent::Compile(*this, Content, Error);
	return Report(Context, Super::IsDataValid(Context), Error);
}

#endif
