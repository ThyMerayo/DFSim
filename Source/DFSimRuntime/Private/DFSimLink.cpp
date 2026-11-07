// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimLink.h"

#include "DFSimLog.h"
#include "DFSimNetworkSubsystem.h"
#include "DFSimRelay.h"
#include "DFSimSubsystem.h"

ADFSimLink::ADFSimLink()
{
	bReplicates = true;
	bOnlyRelevantToOwner = true;
	bAlwaysRelevant = false;
	SetReplicatingMovement(false);
	PrimaryActorTick.bCanEverTick = false;
}

bool ADFSimLink::ServerSendMessage_Validate(const TArray<uint8>& Message)
{
	// Returning false disconnects a peer that sends what the protocol never does
	const bool bValid = Message.Num() <= FDFSimRelay::MaxMessageSize;
	if (!bValid)
	{
		UE_LOG(LogDFSimNet, Warning, TEXT("A peer sent a message of %d bytes, over the limit of %d: disconnecting it"), Message.Num(), static_cast<int32>(FDFSimRelay::MaxMessageSize));
	}
	return bValid;
}

void ADFSimLink::ServerSendMessage_Implementation(const TArray<uint8>& Message)
{
	if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(GetWorld()))
	{
		Network->ForwardFromLink(*this, Message);
	}
}

void ADFSimLink::ClientReceiveMessage_Implementation(int32 From, const TArray<uint8>& Message)
{
	if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(GetWorld()))
	{
		Network->ReceiveFromHost(*this, static_cast<uint16>(From), Message);
	}
}

void ADFSimLink::ClientSetPlayerActive_Implementation(int32 Player, bool bActive, int32 FromTick)
{
	if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(GetWorld()))
	{
		Network->SetActiveFromHost(*this, static_cast<uint16>(Player), bActive, static_cast<uint32>(FromTick));
	}
}

void ADFSimLink::ClientBeginLateJoin_Implementation(const FDFSimSessionParams& Params, int32 TotalBytes)
{
	if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(GetWorld()))
	{
		Network->BeginLateJoin(*this, Params, TotalBytes);
	}
}

void ADFSimLink::ClientLateJoinChunk_Implementation(int32 Offset, const TArray<uint8>& Bytes)
{
	if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(GetWorld()))
	{
		Network->ReceiveLateJoinChunk(*this, Offset, Bytes);
	}
}

void ADFSimLink::ClientBeginSession_Implementation(int32 LocalPlayer, const FDFSimSessionParams& Params)
{
	if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(GetWorld()))
	{
		Network->BeginClientSession(*this, static_cast<uint16>(LocalPlayer), Params);
	}
}

void ADFSimLink::ServerRequestContent_Implementation(int64 ContentId)
{
	if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(GetWorld()))
	{
		Network->SendContent(*this, ContentId);
	}
}

void ADFSimLink::ClientContentChunk_Implementation(int64 ContentId, int32 TotalBytes, int32 Offset, const TArray<uint8>& Bytes)
{
	if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(GetWorld()))
	{
		Network->ReceiveContentChunk(*this, ContentId, TotalBytes, Offset, Bytes);
	}
}

void ADFSimLink::ClientContentRefused_Implementation(int64 ContentId)
{
	if (UDFSimNetworkSubsystem* Network = UWorld::GetSubsystem<UDFSimNetworkSubsystem>(GetWorld()))
	{
		Network->ContentRefused(*this, ContentId);
	}
}
