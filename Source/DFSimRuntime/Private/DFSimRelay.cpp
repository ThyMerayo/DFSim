// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimRelay.h"

#include "Lockstep/InputMessage.h"
#include "Lockstep/MessageHeader.h"
#include "Replay/ByteStream.h"

FDFSimRelay::FDFSimRelay(uint16 InMaxPlayers, uint32 InInputDelay)
{
	for (uint16 Player = 0; Player < InMaxPlayers; ++Player)
	{
		FSlot Slot;
		Slot.NextExpected = InInputDelay;
		Slots.Add(Slot);
	}
}

int32 FDFSimRelay::Join(IDFSimRelayPort& Port)
{
	for (int32 Player = 0; Player < Slots.Num(); ++Player)
	{
		if (Slots[Player].Port == nullptr)
		{
			Slots[Player].Port = &Port;
			return Player;
		}
	}
	return INDEX_NONE;
}

int32 FDFSimRelay::Join(IDFSimRelayPort& Port, int32 Seat)
{
	if (!Slots.IsValidIndex(Seat) || Slots[Seat].Port != nullptr)
	{
		return INDEX_NONE;
	}
	Slots[Seat].Port = &Port;
	return Seat;
}

void FDFSimRelay::Leave(uint16 Player)
{
	if (Slots.IsValidIndex(Player))
	{
		Slots[Player].Port = nullptr;
	}
}

int32 FDFSimRelay::NumJoined() const
{
	int32 Count = 0;
	for (const FSlot& Slot : Slots)
	{
		Count += Slot.Port != nullptr ? 1 : 0;
	}
	return Count;
}

ERelayResult FDFSimRelay::Forward(uint16 From, TConstArrayView<uint8> Message)
{
	if (!IsOccupied(From))
	{
		return ERelayResult::UnknownSender;
	}
	if (Message.Num() > MaxMessageSize)
	{
		return ERelayResult::TooLarge;
	}

	// Both messages start, after the header, with the player they are from and a tick
	DFSim::FByteReader Reader(Message.GetData(), Message.Num());
	DFSim::EMessageType Type = DFSim::EMessageType::Input;
	if (!DFSim::FMessageHeader::Read(Reader, Type))
	{
		return ERelayResult::Malformed;
	}
	const uint16 Claimed = Reader.ReadU16();
	const uint32 Mark = Reader.ReadU32();
	if (Reader.bFailed)
	{
		return ERelayResult::Malformed;
	}
	if (Claimed != From)
	{
		return ERelayResult::WrongSender;
	}

	Dispatch(From, Type == DFSim::EMessageType::Input, Mark, Message);
	return ERelayResult::Forwarded;
}

int32 FDFSimRelay::ProxyEmpty(uint32 UpToTick)
{
	// A bound that no sane caller reaches, so a wild tick cannot make the host send forever
	constexpr uint32 MaxPerSeat = 1024;

	int32 Sent = 0;
	for (int32 Player = 0; Player < Slots.Num(); ++Player)
	{
		for (uint32 Count = 0; Slots[Player].Port == nullptr && Slots[Player].NextExpected <= UpToTick && Count < MaxPerSeat; ++Count)
		{
			DFSim::FInputMessage Message;
			Message.Player = static_cast<uint16>(Player);
			Message.Tick = Slots[Player].NextExpected;
			DFSim::FByteWriter Wire;
			DFSim::FMessageHeader::Write(Wire, DFSim::EMessageType::Input);
			// Cannot fail: no commands
			const bool bWritten = Message.Write(Wire);
			(void)bWritten;
			Dispatch(Message.Player, true, Message.Tick, Wire.Bytes);
			++Sent;
		}
	}
	return Sent;
}

void FDFSimRelay::CollectLog(uint32 Tick, TArray<FRelayedMessage>& OutMessages) const
{
	OutMessages.Reset();
	for (const FLogged& Logged : Log)
	{
		if (Logged.bInput ? Logged.Mark >= Tick : Logged.Mark > Tick)
		{
			FRelayedMessage Message;
			Message.From = Logged.From;
			Message.Bytes = Logged.Bytes;
			OutMessages.Add(MoveTemp(Message));
		}
	}
}

void FDFSimRelay::PruneBefore(uint32 Tick)
{
	TArray<FLogged> Kept;
	for (FLogged& Logged : Log)
	{
		if (Logged.bInput ? Logged.Mark >= Tick : Logged.Mark > Tick)
		{
			Kept.Add(MoveTemp(Logged));
		}
	}
	Log = MoveTemp(Kept);
}

void FDFSimRelay::Dispatch(uint16 From, bool bInput, uint32 Mark, TConstArrayView<uint8> Message)
{
	FLogged Logged;
	Logged.From = From;
	Logged.bInput = bInput;
	Logged.Mark = Mark;
	Logged.Bytes = TArray<uint8>(Message.GetData(), Message.Num());
	Log.Add(MoveTemp(Logged));

	if (bInput && Mark >= Slots[From].NextExpected)
	{
		Slots[From].NextExpected = Mark + 1;
	}
	for (int32 Player = 0; Player < Slots.Num(); ++Player)
	{
		if (Player != From && Slots[Player].Port != nullptr)
		{
			Slots[Player].Port->Deliver(From, Message);
		}
	}
}
