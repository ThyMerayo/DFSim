// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"

#include "DFSimContentFactories.generated.h"

// The factories give the menu entries their own names: left alone each shows as "Data Asset", which is what the class they make is called.
// What the content browser's New Asset menu makes of the factory's content assets. An item or a structure made here is given its id on the spot: its name goes
// into the Registry.json of its folder (or above it) with the next id nobody has had, so nobody types an id. The folder needs a registry: the creation is
// refused, with the reason, in a folder that has none.
UCLASS()
class UDFSimItemFactory : public UFactory
{
	GENERATED_BODY()

public:
	UDFSimItemFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
	virtual FString GetDefaultNewAssetName() const override { return TEXT("DA_NewItem"); }
	virtual FText GetDisplayName() const override { return NSLOCTEXT("DFSim", "DA_NewItemName", "DFSim Item"); }
	virtual FText GetToolTip() const override { return NSLOCTEXT("DFSim", "DA_NewItemTip", "An item of the factory: its stack size and id, and its art"); }
};

UCLASS()
class UDFSimStructureFactory : public UFactory
{
	GENERATED_BODY()

public:
	UDFSimStructureFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
	virtual FString GetDefaultNewAssetName() const override { return TEXT("DA_NewStructure"); }
	virtual FText GetDisplayName() const override { return NSLOCTEXT("DFSim", "DA_NewStructureName", "DFSim Structure"); }
	virtual FText GetToolTip() const override { return NSLOCTEXT("DFSim", "DA_NewStructureTip", "A kind of structure of the factory: its machine, and its art"); }
};

// A recipe has no id, so this only gives the asset the name it should have
UCLASS()
class UDFSimRecipeFactory : public UFactory
{
	GENERATED_BODY()

public:
	UDFSimRecipeFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
	virtual FString GetDefaultNewAssetName() const override { return TEXT("DA_NewRecipe"); }
	virtual FText GetDisplayName() const override { return NSLOCTEXT("DFSim", "DA_NewRecipeName", "DFSim Recipe"); }
	virtual FText GetToolTip() const override { return NSLOCTEXT("DFSim", "DA_NewRecipeTip", "What a machine turns into what: the items and the ticks of a batch"); }
};

// A pack takes the pack id of the registry of its folder; in a folder with none, a registry with a new random pack id is made there, which is how a mod starts
UCLASS()
class UDFSimContentPackFactory : public UFactory
{
	GENERATED_BODY()

public:
	UDFSimContentPackFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
	virtual FString GetDefaultNewAssetName() const override { return TEXT("DA_NewPack"); }
	virtual FText GetDisplayName() const override { return NSLOCTEXT("DFSim", "DA_NewPackName", "DFSim Content Pack"); }
	virtual FText GetToolTip() const override { return NSLOCTEXT("DFSim", "DA_NewPackTip", "The items and structures of the base game or of a mod, with its pack id"); }
};
