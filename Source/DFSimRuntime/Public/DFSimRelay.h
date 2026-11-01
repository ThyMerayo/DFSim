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

// A message the relay passed on, for a player who joins later to catch up with
struct FRelayedMessage
{
	uint16 From = 0;
	TArray<uint8> Bytes;
};

// The hub of a listen-server game: every peer sends its messages to the host, which hands them to all the others.
// The relay does not interpret them beyond what keeps one peer from harming the rest: the player of a message must be
// the one whose connection it arrived on, so a peer cannot speak for another, and nothing malformed or oversized is
// passed on. Everything runs on the game thread.
//
// The game has a fixed number of seats, numbered from zero, and a peer takes the lowest empty one when it joins, or
// the one it is given (FDFSimSeatLedger decides who gets which). A seat can be empty at the start, or become empty when its peer leaves, and the game must not wait for it: for every
// empty seat the host sends the empty input, as the player would have, so lockstep goes on (ProxyEmpty). A peer that
// joins later takes an empty seat over from the tick after the last one the host sent for it.
//
// The relay remembers what it relayed from the host's current tick on, which is what a late joiner is sent so that it
// is level with the others; the host tells it how far to forget (PruneBefore).
class DFSIMRUNTIME_API FDFSimRelay
{
public:
	// Larger than the biggest input message (256 commands) with room to spare
	static constexpr int32 MaxMessageSize = 8192;

	// InputDelay is the first tick a seat sends input for, the ticks before it being empty by definition
	FDFSimRelay(uint16 InMaxPlayers, uint32 InInputDelay = 0);

	// Seats a peer in the lowest empty seat and returns its player number, or INDEX_NONE when the game is full. The
	// port must stay valid until Leave.
	[[nodiscard]] int32 Join(IDFSimRelayPort& Port);

	// Seats a peer in the given seat if it is empty: its player number, or INDEX_NONE when the seat is taken or does not
	// exist. The port must stay valid until Leave.
	[[nodiscard]] int32 Join(IDFSimRelayPort& Port, int32 Seat);

	// The peer's connection is gone: its seat is empty, and nothing more is delivered to it or accepted from it
	void Leave(uint16 Player);

	[[nodiscard]] int32 NumJoined() const;
	[[nodiscard]] bool IsFull() const { return NumJoined() >= Slots.Num(); }
	[[nodiscard]] bool IsOccupied(uint16 Player) const { return Slots.IsValidIndex(Player) && Slots[Player].Port != nullptr; }
	[[nodiscard]] int32 NumSeats() const { return Slots.Num(); }

	// Checks a message that arrived from the connection of player From, and hands it to every other peer
	ERelayResult Forward(uint16 From, TConstArrayView<uint8> Message);

	// For every empty seat, relays the empty input for each tick up to UpToTick that the seat has not sent. Returns how
	// many messages that made.
	int32 ProxyEmpty(uint32 UpToTick);

	// The first tick the seat has not sent input for, by a peer or by the host
	[[nodiscard]] uint32 GetNextExpected(uint16 Player) const { return Slots.IsValidIndex(Player) ? Slots[Player].NextExpected : 0; }

	// The messages a player joining when the simulation is at Tick needs, in the order they were relayed: the inputs for
	// that tick and later, and the checksums of checkpoints after it
	void CollectLog(uint32 Tick, TArray<FRelayedMessage>& OutMessages) const;

	// Forgets what a joiner at Tick or later no longer needs
	void PruneBefore(uint32 Tick);

	[[nodiscard]] int32 NumLogged() const { return Log.Num(); }

private:
	struct FSlot
	{
		IDFSimRelayPort* Port = nullptr;
		uint32 NextExpected = 0;
	};

	struct FLogged
	{
		uint16 From = 0;
		bool bInput = false;
		// The tick of an input, the tick count of a checksum
		uint32 Mark = 0;
		TArray<uint8> Bytes;
	};

	void Dispatch(uint16 From, bool bInput, uint32 Mark, TConstArrayView<uint8> Message);

	TArray<FSlot> Slots;
	TArray<FLogged> Log;
};
