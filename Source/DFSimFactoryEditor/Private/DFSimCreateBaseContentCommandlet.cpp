// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimCreateBaseContentCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "DFSimBaseMeshes.h"
#include "DFSimContentAssets.h"
#include "DFSimContentCompiler.h"
#include "DFSimContentRegistry.h"
#include "Factory/FactoryContent.h"

DEFINE_LOG_CATEGORY_STATIC(LogDFSimBaseContent, Log, All);

namespace
{
	// The names of the base game's assets, in the order of the rows of FContent::MakeBase: items by id, kinds by id, recipes by the first kind that works them
	const TCHAR* const ItemNames[] = { TEXT("Ore"), TEXT("Plate"), TEXT("Gear") };
	const TCHAR* const StructureNames[] = { TEXT("Belt"), TEXT("Miner"), TEXT("Furnace"), TEXT("Chest"), TEXT("Assembler") };
	const TCHAR* const RecipeNames[] = { TEXT("MineOre"), TEXT("SmeltPlate"), TEXT("AssembleGear") };

	// Every Data Asset is named DA_<name>, and the registry names an entry by the name of its asset
	FString AssetName(const TCHAR* Name)
	{
		return FString(TEXT("DA_")) + Name;
	}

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

	bool Save(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Package, Asset, *File, Args))
		{
			UE_LOG(LogDFSimBaseContent, Error, TEXT("%s could not be saved"), *File);
			return false;
		}
		return true;
	}
} // namespace

int32 UDFSimCreateBaseContentCommandlet::Main(const FString& Params)
{
	using namespace DFSim;

	const FContent Base = FContent::MakeBase();
	if (Base.NumItems() != UE_ARRAY_COUNT(ItemNames) || Base.Num() != UE_ARRAY_COUNT(StructureNames))
	{
		UE_LOG(LogDFSimBaseContent, Error, TEXT("The built-in base content changed (%d items, %d structures): update the names of this commandlet"), Base.NumItems(), Base.Num());
		return 1;
	}

	const auto Asset = [](const TCHAR* Folder, const TCHAR* Name) { return FString::Printf(TEXT("/DFSim/Base/%s/DA_%s"), Folder, Name); };

	// The registry: the ids the built-in content has
	FDFSimRegistry Registry;
	for (int32 Index = 0; Index < Base.NumItems(); ++Index)
	{
		Registry.Items.Add(FName(*AssetName(ItemNames[Index])), Base.GetItem(static_cast<uint32>(Index) + 1).Id);
	}
	for (int32 Index = 0; Index < Base.Num(); ++Index)
	{
		Registry.Structures.Add(FName(*AssetName(StructureNames[Index])), Base.GetDef(static_cast<uint32>(Index) + 1).Id);
	}
	FString Error;
	if (!Registry.Save(FDFSimRegistry::GetBasePath(), Error))
	{
		UE_LOG(LogDFSimBaseContent, Error, TEXT("%s"), *Error);
		return 1;
	}

	// The art: one material that shows vertex colors, and a mesh for each structure, made in code
	UMaterial* Material = Make<UMaterial>(TEXT("/DFSim/Base/Materials/M_BaseVertexColor"), TEXT("M_BaseVertexColor"));
	DFSimBaseMeshes::SetUpMaterial(*Material);
	TArray<UStaticMesh*> Meshes;
	for (int32 Index = 0; Index < Base.Num(); ++Index)
	{
		const FString MeshName = FString(TEXT("SM_")) + StructureNames[Index];
		UStaticMesh* Mesh = Make<UStaticMesh>(FString::Printf(TEXT("/DFSim/Base/Meshes/%s"), *MeshName), MeshName);
		if (!DFSimBaseMeshes::SetUpMesh(*Mesh, Base.GetDef(static_cast<uint32>(Index) + 1).Id, Material))
		{
			UE_LOG(LogDFSimBaseContent, Error, TEXT("%s could not be made"), *MeshName);
			return 1;
		}
		Meshes.Add(Mesh);
	}

	// The items
	TArray<UDFSimItemDef*> Items;
	for (int32 Index = 0; Index < Base.NumItems(); ++Index)
	{
		UDFSimItemDef* Item = Make<UDFSimItemDef>(Asset(TEXT("Items"), ItemNames[Index]), *AssetName(ItemNames[Index]));
		Item->Id = Base.GetItem(static_cast<uint32>(Index) + 1).Id;
		Item->StackSize = Base.GetItem(static_cast<uint32>(Index) + 1).StackSize;
		Item->DisplayName = FText::FromString(ItemNames[Index]);
		Items.Add(Item);
	}

	// The recipes and the structures that work them
	TArray<UDFSimRecipeDef*> Recipes;
	TArray<UDFSimStructureDef*> Structures;
	for (int32 Index = 0; Index < Base.Num(); ++Index)
	{
		const FStructureDef& Def = Base.GetDef(static_cast<uint32>(Index) + 1);
		const FMachineParams& Machine = Base.GetMachine(Def);
		UDFSimStructureDef* Structure = Make<UDFSimStructureDef>(Asset(TEXT("Structures"), StructureNames[Index]), *AssetName(StructureNames[Index]));
		Structure->Id = Def.Id;
		Structure->bRequiresOre = Def.bRequiresOre;
		Structure->DisplayName = FText::FromString(StructureNames[Index]);
		Structure->Mesh = Meshes[Index];
		Structure->Material = Material;
		Structure->Machine.InputSlots = Machine.InputSlots;
		Structure->Machine.InputLimit = Machine.InputLimit;
		Structure->Machine.OutputLimit = Machine.OutputLimit;
		Structure->Machine.HandOnInterval = Machine.HandOnInterval;
		Structure->Machine.Recipe = nullptr;
		if (const FRecipe* Recipe = Base.GetRecipe(Machine))
		{
			// The recipes are named by row, and the rows are in the order the structures first work them
			const int32 Row = Machine.Recipe;
			if (Row >= Recipes.Num())
			{
				UDFSimRecipeDef* Made = Make<UDFSimRecipeDef>(Asset(TEXT("Recipes"), RecipeNames[Row]), *AssetName(RecipeNames[Row]));
				Made->Ticks = Recipe->Ticks;
				Made->Inputs.Reset();
				Made->Outputs.Reset();
				for (int32 Line = 0; Line < Recipe->NumInputs; ++Line)
				{
					FDFSimRecipeLine& Input = Made->Inputs.AddDefaulted_GetRef();
					Input.Item = Items[Recipe->Inputs[Line].Item - 1];
					Input.Amount = Recipe->Inputs[Line].Amount;
				}
				for (int32 Line = 0; Line < Recipe->NumOutputs; ++Line)
				{
					FDFSimRecipeLine& Output = Made->Outputs.AddDefaulted_GetRef();
					Output.Item = Items[Recipe->Outputs[Line].Item - 1];
					Output.Amount = Recipe->Outputs[Line].Amount;
				}
				Recipes.Add(Made);
			}
			Structure->Machine.Recipe = Recipes[Row];
		}
		Structures.Add(Structure);
	}

	UDFSimContentPack* Pack = Make<UDFSimContentPack>(TEXT("/DFSim/Base/DA_BasePack"), TEXT("DA_BasePack"));
	Pack->Items.Reset();
	Pack->Structures.Reset();
	for (UDFSimItemDef* Item : Items)
	{
		Pack->Items.Add(Item);
	}
	for (UDFSimStructureDef* Structure : Structures)
	{
		Pack->Structures.Add(Structure);
	}

	bool bSaved = Save(Material);
	for (UStaticMesh* Mesh : Meshes)
	{
		bSaved &= Save(Mesh);
	}
	for (UDFSimItemDef* Item : Items)
	{
		bSaved &= Save(Item);
	}
	for (UDFSimRecipeDef* Recipe : Recipes)
	{
		bSaved &= Save(Recipe);
	}
	for (UDFSimStructureDef* Structure : Structures)
	{
		bSaved &= Save(Structure);
	}
	bSaved &= Save(Pack);
	if (!bSaved)
	{
		return 1;
	}

	// What was made must compile to what it was made from
	FContent Compiled;
	if (!DFSimContent::Compile(*Pack, Compiled, Error))
	{
		UE_LOG(LogDFSimBaseContent, Error, TEXT("The assets made do not compile: %s"), *Error);
		return 1;
	}
	if (Compiled.Hash() != Base.Hash())
	{
		UE_LOG(LogDFSimBaseContent, Error, TEXT("The assets made compile to another table than the built-in base content (hash %016llx, not %016llx)"), Compiled.Hash(), Base.Hash());
		return 1;
	}
	UE_LOG(LogDFSimBaseContent, Display, TEXT("Made %d items, %d recipes and %d structures and the pack, which compile to the built-in base content (hash %016llx)"), Items.Num(), Recipes.Num(),
		Structures.Num(), Base.Hash());
	return 0;
}
