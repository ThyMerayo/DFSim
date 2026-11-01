// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimSeatLedger.h"

FDFSimSeatLedger::FDFSimSeatLedger(int32 InNumSeats)
{
	Owners.SetNum(FMath::Max(InNumSeats, 0));
}

FDFSimSeatLedger::FAssignment FDFSimSeatLedger::Assign(const FString& PlayerId, TFunctionRef<bool(int32)> IsOccupied) const
{
	FAssignment Assignment;
	const int32 Own = FindSeatOf(PlayerId);
	if (Own != INDEX_NONE)
	{
		Assignment.Seat = Own;
		Assignment.bReturning = true;
		return Assignment;
	}
	for (int32 Seat = 0; Seat < Owners.Num(); ++Seat)
	{
		if (!IsKept(Seat) && !IsOccupied(Seat))
		{
			Assignment.Seat = Seat;
			break;
		}
	}
	return Assignment;
}

void FDFSimSeatLedger::Claim(int32 Seat, const FString& PlayerId)
{
	if (PlayerId.IsEmpty() || !Owners.IsValidIndex(Seat))
	{
		return;
	}
	for (FString& Owner : Owners)
	{
		if (Owner == PlayerId)
		{
			Owner.Reset();
		}
	}
	Owners[Seat] = PlayerId;
}

bool FDFSimSeatLedger::Release(int32 Seat)
{
	if (!IsKept(Seat))
	{
		return false;
	}
	Owners[Seat].Reset();
	return true;
}

int32 FDFSimSeatLedger::FindSeatOf(const FString& PlayerId) const
{
	return PlayerId.IsEmpty() ? INDEX_NONE : Owners.IndexOfByKey(PlayerId);
}

int32 FDFSimSeatLedger::NumKept() const
{
	int32 Count = 0;
	for (const FString& Owner : Owners)
	{
		Count += Owner.IsEmpty() ? 0 : 1;
	}
	return Count;
}
