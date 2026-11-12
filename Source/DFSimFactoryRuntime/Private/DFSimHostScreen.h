// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "DFSimContentSession.h"
#include "DFSimSessionParams.h"

class UWorld;

// The screen where the host chooses the game's mods, its seats and its settings (seed, players to start, input delay, tick rate) before hosting. The model holds what is chosen and makes the
// parameters of the session from it; the screen is a Slate widget over it.
class FDFSimHostModel
{
public:
	// The parameters the screen starts from: their mods are chosen, and their other values are kept
	explicit FDFSimHostModel(const FDFSimSessionParams& InTemplate);

	// Lists the mod packs the asset registry knows again
	void Refresh();

	[[nodiscard]] const TArray<DFSimContent::FModInfo>& GetMods() const;
	[[nodiscard]] bool IsChosen(uint64 PackId) const;
	void SetChosen(uint64 PackId, bool bChosen);

	// The terrain assets the registry knows, and the one the game is played on: 0 is the terrain the seed makes
	[[nodiscard]] const TArray<DFSimContent::FTerrainInfo>& GetTerrains() const;
	[[nodiscard]] uint64 GetTerrain() const;
	void SetTerrain(uint64 Hash);

	// The seats of the game, 1 to 16. The players to start with can never be more, and a game that starts with all its seats keeps doing so as they change
	[[nodiscard]] int32 GetPlayers() const;
	void SetPlayers(int32 InPlayers);

	// How many players the game waits for before it starts, 1 to the seats; the other seats are empty until someone joins late
	[[nodiscard]] int32 GetStart() const;
	void SetStart(int32 InStart);

	// What seeds the world, so that the same seed is the same game
	[[nodiscard]] int64 GetSeed() const;
	void SetSeed(int64 InSeed);

	// Ticks between a command and its running, 0 to 30; it must cover the network latency, and the longer it is the later a click shows
	[[nodiscard]] int32 GetInputDelay() const;
	void SetInputDelay(int32 InInputDelay);

	// Ticks of the simulation a second, 1 to 120
	[[nodiscard]] int32 GetTickRate() const;
	void SetTickRate(int32 InTickRate);

	// The parameters of the session with the chosen mods in them. False, with the reason, when the mods cannot make a game (a chosen mod that is not there)
	[[nodiscard]] bool BuildParams(FDFSimSessionParams& OutParams, FString& OutError) const;

private:
	FDFSimSessionParams Template;
	TArray<DFSimContent::FModInfo> Mods;
	TSet<uint64> Chosen;
	TArray<DFSimContent::FTerrainInfo> Terrains;
	uint64 Terrain = 0;
	int32 Players = 1;
	int32 Start = 1;
	int64 Seed = 0;
	int32 InputDelay = 4;
	int32 TickRate = 30;
};

namespace DFSimHostScreen
{
	DECLARE_DELEGATE_OneParam(FOnHost, const FDFSimSessionParams&);

	// Shows the screen over the game's viewport and gives the mouse to it. Choosing Host builds the parameters and calls OnHost with them, and the screen goes
	// away; when the mods cannot make a game the screen says why and stays. False when there is no viewport to show it in
	[[nodiscard]] bool Show(UWorld& World, const FDFSimSessionParams& Template, FOnHost OnHost);

	void Hide();

	[[nodiscard]] bool IsShown();
} // namespace DFSimHostScreen
