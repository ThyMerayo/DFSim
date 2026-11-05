// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR

class UObject;

// The registry of a content pack: the file that says which permanent id each item and each structure has. It is a Registry.json in the folder of the pack's
// assets, kept in source control next to them, so that ids are given once, can be reviewed, and are never reused: an id that was given up goes on the retired list
// and stays there. The name of an entry is the name of its asset, which is DA_<name> for every
// Data Asset.
//
//   { "items": { "DA_Ore": 1 }, "structures": { "DA_Belt": 1 }, "retiredItems": [], "retiredStructures": [] }
//
// The editor refuses to save an asset whose id is not the registry's (see IsDataValid of the assets), which is how a pack is kept consistent with it. Nothing of
// this exists in a game: the ids are in the assets.
struct DFSIMFACTORYRUNTIME_API FDFSimRegistry
{
	TMap<FName, int32> Items;
	TMap<FName, int32> Structures;
	TArray<int32> RetiredItems;
	TArray<int32> RetiredStructures;

	// Reads a registry. False, with the reason, when the file is missing, is not a registry, or contradicts itself (see Check)
	[[nodiscard]] bool Load(const FString& Path, FString& OutError);

	// Writes it, entries in the order of their ids so that a change shows as one line
	[[nodiscard]] bool Save(const FString& Path, FString& OutError) const;

	// What is wrong with the registry itself: an id out of range, two names with one id, an id both in use and retired. Empty when nothing is
	[[nodiscard]] FString Check() const;

	// What is wrong with an asset of this name having this id: it is not in the registry, the registry gives another id, or the id is retired. Empty when
	// nothing is
	[[nodiscard]] FString CheckItem(FName Name, int32 Id) const;
	[[nodiscard]] FString CheckStructure(FName Name, int32 Id) const;

	// The next id nobody has had: one more than the highest in use or retired
	[[nodiscard]] int32 NextItemId() const;
	[[nodiscard]] int32 NextStructureId() const;

	// Gives a name the next id and returns it, or returns 0 with the reason in OutError when the name is already in the registry or the ids have run out
	[[nodiscard]] int32 AddItem(FName Name, FString& OutError);
	[[nodiscard]] int32 AddStructure(FName Name, FString& OutError);

	// Gives up the id of a name: the name leaves the registry and its id goes on the retired list, where it stays. Returns the id, or 0 with the reason in
	// OutError when the name is not in the registry
	[[nodiscard]] int32 RetireItem(FName Name, FString& OutError);
	[[nodiscard]] int32 RetireStructure(FName Name, FString& OutError);

	// The registry that governs an asset: the Registry.json in the folder of its package or in the nearest folder above it. False when there is none
	[[nodiscard]] static bool FindFor(const UObject& Asset, FString& OutPath);

	// The same for the package of an asset, by its name (/DFSim/Base/Items/DA_Ore)
	[[nodiscard]] static bool FindForPackage(const FString& PackageName, FString& OutPath);

	// The registry of the base game's pack
	[[nodiscard]] static FString GetBasePath();
};

#endif
