// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

class UDFSimContentPack;

// A mod a player lacks, sent by the host. What the simulation reads of a pack is small, a few numbers for each item, recipe and structure, and everything else is
// art, which a peer without the mod can play without. So the host sends that data (the bundle, which names the assets of the art and the art package that
// holds them, see DFSimArtPackage.h) and the peer makes a pack of it, which stands where the installed pack would for the rest of the session. The peer still checks the table it makes against
// the hash the host gave (see BuildSessionContent), so a bundle that does not make the host's table is refused as an installed mod of another version is.
//
// The bundle holds data and nothing that runs: no assets are loaded from it and the numbers are checked as the compiler checks every pack, so a host can
// make a peer play its game and nothing else. The fetched packs live until the process ends or ForgetFetchedMods; they are not written to disk.
namespace DFSimContent
{
	// A bundle bigger than this is not sent, and not accepted
	constexpr int32 MaxModBundleBytes = 1024 * 1024;

	// The host: the data of a pack the simulation reads, as bytes. False, with the reason, when the pack has something that cannot be sent (an empty entry, an
	// item of no pack that can be found) or the bundle is bigger than MaxModBundleBytes
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool WriteModBundle(const UDFSimContentPack& Pack, TArray<uint8>& OutBytes, FString& OutError);

	// The peer: checks the bytes a host sent for the pack with that pack id and keeps the pack they make, which FindModPack then finds. False, with the reason,
	// when they are not a bundle of that pack or any number of them is out of bounds; nothing is kept then
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool StoreFetchedMod(uint64 PackId, TConstArrayView<uint8> Bytes, FString& OutError);

	// The fetched pack with that pack id, or null when there is none or its references (to the items of other packs) cannot be resolved
	[[nodiscard]] DFSIMFACTORYRUNTIME_API const UDFSimContentPack* FindFetchedMod(uint64 PackId);

	DFSIMFACTORYRUNTIME_API void ForgetFetchedMods();
} // namespace DFSimContent
