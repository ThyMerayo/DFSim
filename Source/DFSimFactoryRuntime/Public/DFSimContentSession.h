// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "Factory/FactoryContent.h"
#include "Factory/FactoryTerrain.h"
#include "Lockstep/Simulation.h"

namespace DFSim
{
	struct FReplay;
	struct FSnapshot;
} // namespace DFSim
class UDFSimContentPack;
class UDFSimNetworkSubsystem;
struct FDFSimSessionParams;

// The content a game session runs on: the base game and the mods the host chose. The host names its mods in the session's parameters, with the hash of the
// table they make, and every peer builds the table from the packs it has and refuses to play when it is not that one. So a player who lacks a mod, or has
// another version of it, is told so at the start and does not join a game that would desync at once.
//
// A mod pack is found by its pack id in the asset registry, which has the pack id as a tag (UDFSimContentPack::GetAssetRegistryTags), so nothing is loaded
// but the packs of the session. In a packaged game the pack must be in the cook (see Content assets).
namespace DFSimContent
{
	// A pack id the way it is written, 16 hex digits, and read back. False for anything else
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FString PackIdToString(uint64 PackId);
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool ParsePackId(const FString& Text, uint64& OutPackId);

	// A list of pack ids separated by commas, as a command line gives them. False, with the reason, when one is not a pack id
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool ParsePackIds(const FString& List, TArray<uint64>& OutPackIds, FString& OutError);

	// A mod pack the asset registry knows, as a screen lists it
	struct FModInfo
	{
		uint64 PackId = 0;
		FString Name;
	};

	// Every mod pack the asset registry knows (the base game's is not one), by name. The registry is scanned to the end first, so a game that has just started
	// lists them all. Nothing is loaded.
	DFSIMFACTORYRUNTIME_API void ListModPacks(TArray<FModInfo>& OutMods);

	// The pack of a mod by its pack id, loaded: the installed one the asset registry knows, or else one fetched from the host (see DFSimModBundle.h). Null when
	// there is neither
	[[nodiscard]] DFSIMFACTORYRUNTIME_API const UDFSimContentPack* FindModPack(uint64 PackId);

	// Makes an installed mod invisible to this process (not listed, not found), as if it were not installed: a peer that hides a mod fetches it from the host.
	// For tests and playtests (-DFSimHideMods=<pack ids>, see SetUpNetwork)
	DFSIMFACTORYRUNTIME_API void SetModHidden(uint64 PackId, bool bHidden);

	// The content of the base game and the given mods. False, with the reason, when a mod is missing (every missing pack id is named), the base pack is
	// not there, or the packs do not compile together
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool BuildContent(TConstArrayView<uint64> Mods, DFSim::FContent& OutContent, FString& OutError);

	// A terrain asset the asset registry knows, as a screen lists it
	struct FTerrainInfo
	{
		uint64 Hash = 0;
		FString Name;
	};

	// Every terrain asset the asset registry knows, by name. Nothing is loaded.
	DFSIMFACTORYRUNTIME_API void ListTerrains(TArray<FTerrainInfo>& OutTerrains);

	// The terrain with that hash, from the asset the asset registry knows it in. False, with the reason, when there is no such asset or its bytes are not terrain
	// with that hash. Terrains are not sent by the host, as mods are: a terrain belongs to a map, and every peer has the maps of the game (in a packaged game the
	// asset must be in the cook).
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool FindTerrain(uint64 Hash, DFSim::FTerrain& OutTerrain, FString& OutError);

	// The host: puts the mods and the hash of their table in the parameters of a session, and the terrain's hash (0: the one the seed makes). False, with the
	// reason, when BuildContent fails or there is no terrain with that hash
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool SetUpSession(FDFSimSessionParams& Params, TConstArrayView<uint64> Mods, FString& OutError, uint64 TerrainHash = 0);

	// The host, from the command line: -DFSimMods=<pack ids> and -DFSimTerrain=<terrain hash, 16 hex digits> set the mods and the terrain of the session; with neither
	// the parameters are left as they are. False, with the reason, when one is not usable
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool SetUpSessionFromCommandLine(FDFSimSessionParams& Params, FString& OutError);

	// Every peer: the content a session's parameters name. False, with the reason, when a mod is missing or the table is not the one the host has
	[[nodiscard]] DFSIMFACTORYRUNTIME_API bool BuildSessionContent(const FDFSimSessionParams& Params, DFSim::FContent& OutContent, FString& OutError);

	// The simulation of a factory game from its parameters, the factory of the network subsystem (see UDFSimNetworkSubsystem). Null, with the reason logged,
	// when the content cannot be built: the peer cannot play that game
	[[nodiscard]] DFSIMFACTORYRUNTIME_API TUniquePtr<DFSim::ISimulation> MakeSessionSimulation(const FDFSimSessionParams& Params);

	// Sets a network subsystem up for the factory game, on every peer: games are made from the session's parameters (MakeSessionSimulation), and a peer that lacks
	// a mod the host's game uses asks the host for it and plays once it has it (see DFSimModBundle.h), where it would otherwise refuse the game. Also reads
	// -DFSimHideMods=<pack ids>, the mods to hide as if they were not installed
	DFSIMFACTORYRUNTIME_API void SetUpNetwork(UDFSimNetworkSubsystem& Network);

	// A saved game and a recorded one list the mods they were made with (FSnapshot::ContentPacks, FReplay::ContentPacks), so they are loaded into a simulation
	// of that content, or refused with the missing mods named. Null, with the reason logged, when the content cannot be built or the state does not load
	// into it; a replay's simulation is at tick 0, a snapshot's at its tick, which is the same state that was saved
	[[nodiscard]] DFSIMFACTORYRUNTIME_API TUniquePtr<DFSim::ISimulation> MakeReplaySimulation(const DFSim::FReplay& Replay);
	[[nodiscard]] DFSIMFACTORYRUNTIME_API TUniquePtr<DFSim::ISimulation> MakeSnapshotSimulation(const DFSim::FSnapshot& Snapshot, uint64 Seed, uint32 SimVersion);
} // namespace DFSimContent
