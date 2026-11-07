// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "DFSimContentSession.h"
#include "DFSimSessionParams.h"

class UWorld;

// The screen where the host chooses the game's mods (and the number of seats) before hosting. The model holds what is chosen and makes the parameters of the
// session from it; the screen is a Slate widget over it.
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

	[[nodiscard]] int32 GetPlayers() const;
	void SetPlayers(int32 InPlayers);

	// The parameters of the session with the chosen mods in them. False, with the reason, when the mods cannot make a game (a chosen mod that is not there)
	[[nodiscard]] bool BuildParams(FDFSimSessionParams& OutParams, FString& OutError) const;

private:
	FDFSimSessionParams Template;
	TArray<DFSimContent::FModInfo> Mods;
	TSet<uint64> Chosen;
	int32 Players = 1;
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
