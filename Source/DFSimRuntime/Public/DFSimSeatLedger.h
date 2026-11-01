// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

// Which player each seat of a hosted game belongs to. A seat stays a player's after they leave, so that when they come
// back they get it again and nobody else is given it: a new player takes the lowest seat that is neither occupied nor
// kept for somebody. Players are told apart by an id the ledger does not interpret (see DFSimIdentity); a player with
// no id is anonymous, takes whatever is free and keeps nothing. The host's seat is occupied for as long as the game is
// hosted, so it is never assigned. Plain C++ on the game thread: the ledger decides, UDFSimNetworkSubsystem carries it
// out.
class DFSIMRUNTIME_API FDFSimSeatLedger
{
public:
	struct FAssignment
	{
		// The seat, or INDEX_NONE when no seat can be given to this player
		int32 Seat = INDEX_NONE;

		// It is the seat already kept for them
		bool bReturning = false;
	};

	explicit FDFSimSeatLedger(int32 InNumSeats);

	// The seat for a player who connects. The one kept for them if they have one, even when it is occupied (the caller
	// replaces whoever is in it); otherwise the lowest seat that is not occupied and not kept for somebody else.
	[[nodiscard]] FAssignment Assign(const FString& PlayerId, TFunctionRef<bool(int32)> IsOccupied) const;

	// The seat is kept for the player from now on, until it is released. A player keeps one seat: an earlier one is
	// given up. Nothing is kept for an anonymous player.
	void Claim(int32 Seat, const FString& PlayerId);

	// The seat is nobody's any more. False when none was kept in it.
	bool Release(int32 Seat);

	// The seat kept for the player, or INDEX_NONE
	[[nodiscard]] int32 FindSeatOf(const FString& PlayerId) const;

	[[nodiscard]] bool IsKept(int32 Seat) const { return Owners.IsValidIndex(Seat) && !Owners[Seat].IsEmpty(); }
	[[nodiscard]] int32 NumSeats() const { return Owners.Num(); }
	[[nodiscard]] int32 NumKept() const;

private:
	// The player each seat is kept for; empty when for nobody
	TArray<FString> Owners;
};
