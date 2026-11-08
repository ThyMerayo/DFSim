// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR

class UObject;

// The registry of a content pack: the file that says which pack it is and which permanent id each item and each structure has in it. It is a Registry.json in the folder of the pack's
// assets, kept in source control next to them, so that ids are given once, can be reviewed, and are never reused: an id that was given up goes on the retired list
// and stays there. The name of an entry is the name of its asset, which is DA_<name> for every
// Data Asset.
//
//   { "pack": "0000000000000000", "items": { "DA_Ore": 1 }, "structures": { "DA_Belt": 1 }, "retiredItems": [], "retiredStructures": [] }
//
// The pack id is 0 for the base game; a mod gets a random 64-bit one when its registry is made, and the id of an item or a structure is that and the number
// here, so two mods never clash. The pack id is written as 16 hex digits, since a JSON number cannot hold 64 bits.
//
// The editor refuses to save an asset whose id is not the registry's (see IsDataValid of the assets), which is how a pack is kept consistent with it. Nothing of
// this exists in a game: the ids are in the assets.
struct DFSIMFACTORYRUNTIME_API FDFSimRegistry
{
	// The pack this registry is of
	uint64 Pack = 0;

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

	// The names in the registry that no asset has, in the order of their ids: AssetNames are the names of the item (structure) assets in the registry's folder and
	// below. An entry like that is an asset that was deleted without giving up its id: the name still has the id, so a new asset by the name would take it, and
	// whatever refers to the old kind (a save, a replay, another mod) would find the new one
	[[nodiscard]] TArray<FName> UnusedItems(const TSet<FName>& AssetNames) const;
	[[nodiscard]] TArray<FName> UnusedStructures(const TSet<FName>& AssetNames) const;

	// The same for the registry at Path, with the assets looked up in the asset registry. False, with the reason, when the registry cannot be read
	[[nodiscard]] static bool FindUnused(const FString& Path, TArray<FName>& OutItems, TArray<FName>& OutStructures, FString& OutError);

	// A new random pack id: not 0, which is the base game's
	[[nodiscard]] static uint64 MakePackId();

	// Makes a registry with a new pack id and no entries in the folder of a package, for a mod that has none. OutPath is its path
	[[nodiscard]] static bool CreateFor(const FString& PackageName, FString& OutPath, FString& OutError);

	// The registry that governs an asset: the Registry.json in the folder of its package or in the nearest folder above it. False when there is none
	[[nodiscard]] static bool FindFor(const UObject& Asset, FString& OutPath);

	// The same for the package of an asset, by its name (/DFSim/Base/Items/DA_Ore)
	[[nodiscard]] static bool FindForPackage(const FString& PackageName, FString& OutPath);

	// The registry of the base game's pack
	[[nodiscard]] static FString GetBasePath();
};

#endif
