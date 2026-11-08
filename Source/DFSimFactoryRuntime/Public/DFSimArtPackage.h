// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

// The art of a mod, as a package: a pak file of the assets its structures draw with (meshes, materials, textures). The mod's bundle (see DFSimModBundle.h) says
// only which art package the mod has, by its hash, and the structures it belongs to by the paths of their assets; the package itself is a separate piece of
// content that a peer asks the host for, and the host sends it in the paced chunks of every content. A peer that does not get it plays with the plain blocks:
// the art is not the game, so nothing waits on it beyond the start of the game, and a package that fails any check below is dropped and the mod is played as
// blocks.
//
// A package is a pak made for the platform of the peer that mounts it (a cooked one for a game, an uncooked one for the editor), so what a host sends is what it
// has: the host serves a package it has for the platform it runs on, and a peer of another platform needs one of its own from another source (a workshop, as the
// platforms have them), which this does not do yet. The package a peer gets is kept on disk by its hash, so it is fetched once.
//
// A package is somebody else's content, so before it is mounted it must pass what can be checked of a pak: every file in it is an asset file (no config, no
// libraries, no scripts), under a content root of the plugin, and none replaces a file that is installed (a package whose files are all installed is not
// mounted, as it adds nothing); and when it is mounted, every asset in it is of a kind of art (static mesh, material, material instance, texture) and refers
// only to the engine's assets, the game's, and its own. That keeps what a mod can run to what the engine does to draw a mesh with a material, but it is not
// yet a boundary to trust a host that is a stranger with: see docs/content-assets.md.
namespace DFSimContent
{
	// A package bigger than this is not sent, and not accepted
	constexpr int32 MaxArtPackageBytes = 64 * 1024 * 1024;

	// The host: the hash of the art package of the mod with that pack id, or 0 when it has none. It is a file named for the pack id in the art folder of the
	// project (Saved/DFSimArt) or the plugin (Art), or a package this peer fetched
	[[nodiscard]] DFSIMFACTORYRUNTIME_API uint64 FindArtPackage(uint64 PackId);

	// The host: the bytes of the package with that hash, if it still is the file it hashed to
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool ReadArtPackage(uint64 Hash, TArray<uint8>& OutBytes);

	// The peer: a mod's bundle said it has the art package with this hash, which this peer may be asked for (see IsArtExpected)
	DFSIMFACTORYRUNTIME_API void ExpectArt(uint64 PackId, uint64 Hash);
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool IsArtExpected(uint64 Hash);
	[[nodiscard]] DFSIMFACTORYRUNTIME_API uint64 ExpectedArtOf(uint64 PackId);

	// The peer: whether the package is here and in use, mounting it from the folder of fetched packages if it was fetched in an earlier session
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool HasArt(uint64 Hash);

	// The peer: checks the bytes a host sent against the hash and everything above, keeps them in the folder of fetched packages and mounts them. False, with the
	// reason, when any check fails: nothing is kept then
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool StoreArtPackage(uint64 Hash, TConstArrayView<uint8> Bytes, FString& OutError);

	// The same checks for a pak file that is already on disk, which is mounted when it passes (for a package a host has made and for tests)
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool InstallArtPackage(const FString& PakPath, FString& OutError);

	// Whether the path of an asset in a bundle is one a structure may name: a long package path under a root of the game or the engine
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool IsArtPathAllowed(const FString& ObjectPath);

	// Unmounts what was mounted and forgets what was fetched, and deletes the fetched files (for tests)
	DFSIMFACTORYRUNTIME_API void ForgetArt();
} // namespace DFSimContent
