// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimLoopbackNetwork.h"

#include "DFSimSubsystem.h"

class FDFSimLoopbackNetwork::FEndpoint : public IDFSimTransport
{
public:
	FEndpoint(FDFSimLoopbackNetwork& InNetwork, uint16 InPlayer) : Network(InNetwork.AsShared()), Player(InPlayer) {}

	virtual void SendToOthers(TConstArrayView<uint8> Message) override
	{
		for (const FPeer& Peer : Network->Peers)
		{
			if (Peer.Player != Player)
			{
				FMessage Queued;
				Queued.From = Player;
				Queued.To = Peer.Player;
				Queued.Bytes = Message;
				Network->Queue.Add(MoveTemp(Queued));
			}
		}
	}

private:
	TSharedRef<FDFSimLoopbackNetwork> Network;
	uint16 Player;
};

TSharedRef<IDFSimTransport> FDFSimLoopbackNetwork::AddPeer(uint16 Player, UDFSimSubsystem& Subsystem)
{
	FPeer Peer;
	Peer.Player = Player;
	Peer.Subsystem = &Subsystem;
	Peers.Add(Peer);
	return MakeShared<FEndpoint>(*this, Player);
}

int32 FDFSimLoopbackNetwork::Deliver()
{
	TArray<FMessage> Arriving = MoveTemp(Queue);
	Queue.Reset();

	int32 NotAccepted = 0;
	for (const FMessage& Message : Arriving)
	{
		for (const FPeer& Peer : Peers)
		{
			if (Peer.Player == Message.To && Peer.Subsystem.IsValid())
			{
				if (Peer.Subsystem->ReceiveMessage(Message.From, Message.Bytes) != DFSim::EReceiveResult::Accepted)
				{
					++NotAccepted;
				}
			}
		}
	}
	return NotAccepted;
}
