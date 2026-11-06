// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"

#include "DFSimContentFactories.generated.h"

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
};

UCLASS()
class UDFSimStructureFactory : public UFactory
{
	GENERATED_BODY()

public:
	UDFSimStructureFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
	virtual FString GetDefaultNewAssetName() const override { return TEXT("DA_NewStructure"); }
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
};
