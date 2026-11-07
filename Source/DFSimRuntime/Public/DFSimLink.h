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

	// Host to peer: somebody started or stopped playing that seat
	UFUNCTION(Client, Reliable)
	void ClientSetPlayerActive(int32 Player, bool bActive, int32 FromTick);

	// Host to a peer that joins a game in progress: the game's parameters, then TotalBytes of join bundle in chunks
	UFUNCTION(Client, Reliable)
	void ClientBeginLateJoin(const FDFSimSessionParams& Params, int32 TotalBytes);

	UFUNCTION(Client, Reliable)
	void ClientLateJoinChunk(int32 Offset, const TArray<uint8>& Bytes);

	// Peer to host: the peer lacks a piece of content the game names (the factory game's mods) and asks for it
	UFUNCTION(Server, Reliable)
	void ServerRequestContent(int64 ContentId);

	// Host to peer: a chunk of the piece of content that was asked for, which is TotalBytes long; the chunks come in order
	UFUNCTION(Client, Reliable)
	void ClientContentChunk(int64 ContentId, int32 TotalBytes, int32 Offset, const TArray<uint8>& Bytes);

	// Host to peer: the host cannot give that piece of content
	UFUNCTION(Client, Reliable)
	void ClientContentRefused(int64 ContentId);
};
