// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

// How the messages of a lockstep game reach the other peers. Whatever carries them (a listen-server relay, sockets,
// an online subsystem's sessions) implements this; the subsystem does not care.
//
// Delivery must be reliable: a lost input message stalls every peer on that tick for good. Order and duplicates do
// not matter. On the receiving side the transport hands each message to UDFSimSubsystem::ReceiveMessage together
// with the player it came from, taken from the connection it arrived on and never from the message itself.
class IDFSimTransport
{
public:
	virtual ~IDFSimTransport() = default;

	// Sends one message to every other peer of the game
	virtual void SendToOthers(TConstArrayView<uint8> Message) = 0;
};
