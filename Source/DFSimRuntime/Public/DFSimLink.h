// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DFSimSessionParams.h"

#include "DFSimLink.generated.h"

// The connection between the host and one remote peer: a replicated actor the host spawns for each joining player,
// owned by that player's controller so that its RPCs travel on that player's connection. They are reliable and
// ordered, so no message is lost and the start of the game reaches a peer before the first message does.
// The game does not use it directly; see UDFSimNetworkSubsystem.
UCLASS(NotBlueprintable, Transient)
class DFSIMRUNTIME_API ADFSimLink : public AActor
{
	GENERATED_BODY()

public:
	ADFSimLink();

	// Peer to host: a message for the other peers
	UFUNCTION(Server, Reliable, WithValidation)
	void ServerSendMessage(const TArray<uint8>& Message);

	// Host to peer: a message from another player
	UFUNCTION(Client, Reliable)
	void ClientReceiveMessage(int32 From, const TArray<uint8>& Message);

	// Host to peer: everybody has joined, the game starts
	UFUNCTION(Client, Reliable)
	void ClientBeginSession(int32 LocalPlayer, const FDFSimSessionParams& Params);
};
