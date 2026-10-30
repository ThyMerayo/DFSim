// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimRelay.h"

#include "Lockstep/MessageHeader.h"
#include "Replay/ByteStream.h"

int32 FDFSimRelay::Join(IDFSimRelayPort& Port)
{
	if (IsFull())
	{
		return INDEX_NONE;
	}
	return Ports.Add(&Port);
}

void FDFSimRelay::Leave(uint16 Player)
{
	if (Ports.IsValidIndex(Player))
	{
		Ports[Player] = nullptr;
	}
}

ERelayResult FDFSimRelay::Forward(uint16 From, TConstArrayView<uint8> Message)
{
	if (!Ports.IsValidIndex(From) || Ports[From] == nullptr)
	{
		return ERelayResult::UnknownSender;
	}
	if (Message.Num() > MaxMessageSize)
	{
		return ERelayResult::TooLarge;
	}

	// Both messages start, after the header, with the player they are from
	DFSim::FByteReader Reader(Message.GetData(), Message.Num());
	DFSim::EMessageType Type = DFSim::EMessageType::Input;
	if (!DFSim::FMessageHeader::Read(Reader, Type))
	{
		return ERelayResult::Malformed;
	}
	const uint16 Claimed = Reader.ReadU16();
	if (Reader.bFailed)
	{
		return ERelayResult::Malformed;
	}
	if (Claimed != From)
	{
		return ERelayResult::WrongSender;
	}

	for (int32 Player = 0; Player < Ports.Num(); ++Player)
	{
		if (Player != From && Ports[Player] != nullptr)
		{
			Ports[Player]->Deliver(From, Message);
		}
	}
	return ERelayResult::Forwarded;
}
