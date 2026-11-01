// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

// How a peer tells the host who it is, so that the host can give a returning player their own seat (FDFSimSeatLedger).
// The id travels in the login URL, as an option: open <host>?DFSimId=<id>. It is not authentication, whoever sends an id
// is that player to the host, which is acceptable for a co-op game among friends; an authenticated identity from an
// online service is to replace it.
namespace DFSimIdentity
{
	constexpr const TCHAR* LoginOption = TEXT("DFSimId");

	// The longest id the host accepts, so that a peer cannot make it keep or log something huge
	constexpr int32 MaxLength = 64;

	// Letters, digits, '-' and '_', between 1 and MaxLength of them
	DFSIMRUNTIME_API bool IsValidId(const FString& Id);

	// This installation's id: -DFSimPlayerId=<id> when given (to be several players on one machine), otherwise the one
	// kept in the user's settings, made at random and kept the first time it is asked for
	DFSIMRUNTIME_API FString GetLocalId();

	// The address a peer connects to, with an id as its login option
	DFSIMRUNTIME_API FString MakeJoinURL(const FString& Address, const FString& Id);
	DFSIMRUNTIME_API FString MakeJoinURL(const FString& Address);

	// The id in a login URL as the host received it, or an empty string when it has none or it is not acceptable
	DFSIMRUNTIME_API FString IdFromURL(const FString& URL);
} // namespace DFSimIdentity
