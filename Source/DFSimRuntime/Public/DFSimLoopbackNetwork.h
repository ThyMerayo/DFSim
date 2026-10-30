// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "DFSimTransport.h"

class UDFSimSubsystem;

// An in-process network between subsystems, for tests and for trying a game with several peers in one process.
// Messages are queued when sent and handed over when Deliver is called, so the caller decides how long they are on
// their way. They arrive in the order they were sent, reliably.
class DFSIMRUNTIME_API FDFSimLoopbackNetwork : public TSharedFromThis<FDFSimLoopbackNetwork>
{
public:
	// The transport for the peer that is the given player; its messages reach every other peer added to the network
	[[nodiscard]] TSharedRef<IDFSimTransport> AddPeer(uint16 Player, UDFSimSubsystem& Subsystem);

	// Hands every queued message to its receiver. Returns how many the receivers did not accept, which for a
	// healthy game is zero: stale duplicates and out of window messages count too.
	int32 Deliver();

	[[nodiscard]] int32 NumQueued() const { return Queue.Num(); }

private:
	class FEndpoint;

	struct FMessage
	{
		uint16 From = 0;
		uint16 To = 0;
		TArray<uint8> Bytes;
	};

	struct FPeer
	{
		uint16 Player = 0;
		TWeakObjectPtr<UDFSimSubsystem> Subsystem;
	};

	TArray<FPeer> Peers;
	TArray<FMessage> Queue;
};
