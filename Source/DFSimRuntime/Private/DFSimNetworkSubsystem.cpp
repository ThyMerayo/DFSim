// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimNetworkSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"

#include "DFSimLink.h"
#include "DFSimSubsystem.h"
#include "DFSimTransport.h"

DEFINE_LOG_CATEGORY_STATIC(LogDFSimNet, Log, All);

// The relay's way to a remote peer: its link
class UDFSimNetworkSubsystem::FRemotePort : public IDFSimRelayPort
{
public:
	FRemotePort(ADFSimLink& InLink, AController& InController) : Link(&InLink), Controller(&InController) {}

	virtual void Deliver(uint16 From, TConstArrayView<uint8> Message) override
	{
		if (ADFSimLink* Target = Link.Get())
		{
			Target->ClientReceiveMessage(From, TArray<uint8>(Message.GetData(), Message.Num()));
		}
	}

	TWeakObjectPtr<ADFSimLink> Link;
	TWeakObjectPtr<AController> Controller;
	uint16 Player = 0;
};

// The relay's way to the host's own game
class UDFSimNetworkSubsystem::FHostPort : public IDFSimRelayPort
{
public:
	explicit FHostPort(UDFSimSubsystem& InSim) : Sim(&InSim) {}

	virtual void Deliver(uint16 From, TConstArrayView<uint8> Message) override
	{
		if (UDFSimSubsystem* Target = Sim.Get())
		{
			(void)Target->ReceiveMessage(From, Message);
		}
	}

private:
	TWeakObjectPtr<UDFSimSubsystem> Sim;
};

// The host's game sends through the relay as player 0
class UDFSimNetworkSubsystem::FHostTransport : public IDFSimTransport
{
public:
	explicit FHostTransport(FDFSimRelay& InRelay) : Relay(&InRelay) {}

	virtual void SendToOthers(TConstArrayView<uint8> Message) override { Relay->Forward(0, Message); }

private:
	FDFSimRelay* Relay;
};

// A remote peer's game sends to the host over its link
class UDFSimNetworkSubsystem::FLinkTransport : public IDFSimTransport
{
public:
	explicit FLinkTransport(ADFSimLink& InLink) : Link(&InLink) {}

	virtual void SendToOthers(TConstArrayView<uint8> Message) override
	{
		if (ADFSimLink* Target = Link.Get())
		{
			Target->ServerSendMessage(TArray<uint8>(Message.GetData(), Message.Num()));
		}
	}

private:
	TWeakObjectPtr<ADFSimLink> Link;
};

void UDFSimNetworkSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PostLoginHandle = FGameModeEvents::OnGameModePostLoginEvent().AddUObject(this, &UDFSimNetworkSubsystem::OnPostLogin);
	LogoutHandle = FGameModeEvents::OnGameModeLogoutEvent().AddUObject(this, &UDFSimNetworkSubsystem::OnLogout);
}

void UDFSimNetworkSubsystem::Deinitialize()
{
	FGameModeEvents::OnGameModePostLoginEvent().Remove(PostLoginHandle);
	FGameModeEvents::OnGameModeLogoutEvent().Remove(LogoutHandle);
	StopHosting();
	Super::Deinitialize();
}

bool UDFSimNetworkSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UDFSimNetworkSubsystem::HostSession(const FDFSimSessionParams& Params)
{
	UWorld* World = GetWorld();
	UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(World);
	if (World == nullptr || Sim == nullptr || World->GetNetMode() != NM_ListenServer || Relay.IsValid() || !Factory || !Params.IsValid())
	{
		return false;
	}

	HostParams = Params;
	bStarted = false;
	Relay = MakeUnique<FDFSimRelay>(static_cast<uint16>(Params.PlayerCount));
	LocalPort = MakeUnique<FHostPort>(*Sim);
	const int32 HostPlayer = Relay->Join(*LocalPort);
	check(HostPlayer == 0);

	// Players who connected before the host got here
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* Controller = It->Get(); Controller != nullptr && !Controller->IsLocalController())
		{
			AddRemotePlayer(*Controller);
		}
	}
	if (!bStarted && Relay->IsFull())
	{
		StartGame();
	}
	return true;
}

void UDFSimNetworkSubsystem::StopHosting()
{
	if (UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld()); Sim != nullptr && Relay.IsValid())
	{
		Sim->StopSession();
	}
	for (const TUniquePtr<FRemotePort>& Port : RemotePorts)
	{
		if (ADFSimLink* Link = Port->Link.Get())
		{
			Link->Destroy();
		}
	}
	Relay.Reset();
	LocalPort.Reset();
	RemotePorts.Reset();
	bStarted = false;
}

void UDFSimNetworkSubsystem::ForwardFromLink(ADFSimLink& Link, TConstArrayView<uint8> Message)
{
	// The player is the one this link was given to, whatever the message says
	for (const TUniquePtr<FRemotePort>& Port : RemotePorts)
	{
		if (Port->Link.Get() == &Link)
		{
			const ERelayResult Result = Relay->Forward(Port->Player, Message);
			if (Result != ERelayResult::Forwarded)
			{
				UE_LOG(LogDFSimNet, Warning, TEXT("Dropped a message of player %d (relay result %d)"), Port->Player, static_cast<int32>(Result));
			}
			return;
		}
	}
}

void UDFSimNetworkSubsystem::BeginClientSession(ADFSimLink& Link, uint16 LocalPlayer, const FDFSimSessionParams& Params)
{
	UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld());
	if (Sim == nullptr || !Factory || !Params.IsValid() || LocalPlayer >= Params.PlayerCount)
	{
		UE_LOG(LogDFSimNet, Error, TEXT("The host started a game but this peer cannot join it: set the simulation factory before the host starts"));
		return;
	}
	if (!Sim->StartSession(Params.ToConfig(LocalPlayer), Factory(Params), MakeShared<FLinkTransport>(Link)))
	{
		UE_LOG(LogDFSimNet, Error, TEXT("Could not start the session: one is running already"));
	}
}

void UDFSimNetworkSubsystem::OnPostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	if (GameMode != nullptr && GameMode->GetWorld() == GetWorld() && NewPlayer != nullptr && Relay.IsValid() && !NewPlayer->IsLocalController())
	{
		AddRemotePlayer(*NewPlayer);
		if (!bStarted && Relay->IsFull())
		{
			StartGame();
		}
	}
}

void UDFSimNetworkSubsystem::OnLogout(AGameModeBase* GameMode, AController* Exiting)
{
	if (GameMode == nullptr || GameMode->GetWorld() != GetWorld() || !Relay.IsValid())
	{
		return;
	}
	for (const TUniquePtr<FRemotePort>& Port : RemotePorts)
	{
		if (Port->Controller.Get() == Exiting)
		{
			UE_LOG(LogDFSimNet, Warning, TEXT("Player %d left: the others wait for their input"), Port->Player);
			Relay->Leave(Port->Player);
			if (ADFSimLink* Link = Port->Link.Get())
			{
				Link->Destroy();
			}
		}
	}
}

void UDFSimNetworkSubsystem::AddRemotePlayer(APlayerController& Controller)
{
	if (bStarted || Relay->IsFull())
	{
		UE_LOG(LogDFSimNet, Warning, TEXT("A player joined a game that is full or running; they take no part in it"));
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = &Controller;
	ADFSimLink* Link = GetWorld()->SpawnActor<ADFSimLink>(ADFSimLink::StaticClass(), SpawnParams);
	if (Link == nullptr)
	{
		return;
	}
	TUniquePtr<FRemotePort> Port = MakeUnique<FRemotePort>(*Link, Controller);
	const int32 Player = Relay->Join(*Port);
	check(Player != INDEX_NONE);
	Port->Player = static_cast<uint16>(Player);
	RemotePorts.Add(MoveTemp(Port));
}

void UDFSimNetworkSubsystem::StartGame()
{
	bStarted = true;

	// The peers hear that the game starts before they hear from anybody's game
	for (const TUniquePtr<FRemotePort>& Port : RemotePorts)
	{
		if (ADFSimLink* Link = Port->Link.Get())
		{
			Link->ClientBeginSession(Port->Player, HostParams);
		}
	}

	UDFSimSubsystem* Sim = UWorld::GetSubsystem<UDFSimSubsystem>(GetWorld());
	if (Sim == nullptr || !Sim->StartSession(HostParams.ToConfig(0), Factory(HostParams), MakeShared<FHostTransport>(*Relay)))
	{
		UE_LOG(LogDFSimNet, Error, TEXT("The host could not start its own session"));
	}
}
