// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

// Where the relay hands the messages of one peer's game; the host's own game is one, each remote peer's connection another
class IDFSimRelayPort
{
public:
	virtual ~IDFSimRelayPort() = default;

	// A message from the given player, already checked by the relay
	virtual void Deliver(uint16 From, TConstArrayView<uint8> Message) = 0;
};

enum class ERelayResult : uint8
{
	Forwarded,
	// Bigger than any message of the protocol
	TooLarge,
	// Not a message of this protocol
	Malformed,
	// The message names another player than the one whose connection it arrived on
	WrongSender,
	// That player never joined or has left
	UnknownSender,
};

// The hub of a listen-server game: every peer sends its messages to the host, which hands them to all the others.
// The relay does not interpret them beyond what keeps one peer from harming the rest: the player of a message must be
// the one whose connection it arrived on, so a peer cannot speak for another, and nothing malformed or oversized is
// passed on. Players are numbered in the order they join, from zero, and a player who leaves keeps their number.
// Everything runs on the game thread.
class DFSIMRUNTIME_API FDFSimRelay
{
public:
	// Larger than the biggest input message (256 commands) with room to spare
	static constexpr int32 MaxMessageSize = 8192;

	explicit FDFSimRelay(uint16 InMaxPlayers) : MaxPlayers(InMaxPlayers) {}

	// Adds a peer and returns its player number, or INDEX_NONE when the game is full. The port must stay valid
	// until Leave.
	[[nodiscard]] int32 Join(IDFSimRelayPort& Port);

	// The peer's connection is gone; nothing more is delivered to it or accepted from it
	void Leave(uint16 Player);

	[[nodiscard]] int32 NumJoined() const { return Ports.Num(); }
	[[nodiscard]] bool IsFull() const { return Ports.Num() >= static_cast<int32>(MaxPlayers); }

	// Checks a message that arrived from the connection of player From, and hands it to every other peer
	ERelayResult Forward(uint16 From, TConstArrayView<uint8> Message);

private:
	uint16 MaxPlayers;
	// By player number; null once the peer left
	TArray<IDFSimRelayPort*> Ports;
};
