// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "Factory/FactoryContent.h"

class UDFSimContentPack;
class UDFSimItemDef;
class UDFSimRecipeDef;
class UDFSimStructureDef;

// Turns the Data Assets of a content pack into the table the simulation reads. Every peer that has the same assets gets the same table, since nothing here
// depends on the order the assets were loaded in: items and kinds are sorted by id (the pack first, then the number in it), and the rows of recipes and
// machines follow from that.
namespace DFSimContent
{
	// What is wrong with one asset on its own, or an empty string when nothing is
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FString CheckItem(const UDFSimItemDef& Item);
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FString CheckRecipe(const UDFSimRecipeDef& Recipe);
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FString CheckStructure(const UDFSimStructureDef& Structure);

	// Compiles a pack, or the packs of a session: the base game and the mods. The items come out in the order of their ids and so do the kinds, so the runtime
	// index of each is its position, as in the base content, and it does not depend on the order the packs are given in. A recipe gets a row the first time a
	// kind (taken in order of id) works it, and each kind has a machine row of its own, in the same order. A recipe may use the items of any pack of the set.
	// False, with the reason in OutError, when anything is wrong with the assets, two packs have the same pack id, or the table they make does not pass
	// FContent::Validate; OutContent is empty then.
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool Compile(const UDFSimContentPack& Pack, DFSim::FContent& OutContent, FString& OutError);
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool Compile(TConstArrayView<const UDFSimContentPack*> Packs, DFSim::FContent& OutContent, FString& OutError);

	// The path of the base game's pack
	DFSIMFACTORYRUNTIME_API extern const TCHAR* const BasePackPath;

	// The content of the base game, compiled from its assets the first time it is asked for and kept. If the pack cannot be loaded or compiled the reason is
	// logged as an error and the built-in base content is returned, which is the same table, so a game still starts.
	[[nodiscard]] DFSIMFACTORYRUNTIME_API const DFSim::FContent& GetBaseContent();
} // namespace DFSimContent
