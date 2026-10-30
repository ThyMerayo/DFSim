// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#include "Lockstep/LockstepClient.h"

#include "DFSimSessionParams.generated.h"

// What the host decides for a game and tells every peer when it starts; every peer must run with the same values
USTRUCT(BlueprintType)
struct DFSIMRUNTIME_API FDFSimSessionParams
{
	GENERATED_BODY()

	// How many players the game waits for, the host included; it starts when they have all joined
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int32 PlayerCount = 2;

	// Ticks between issuing a command and running it; it must cover the network latency
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int32 InputDelay = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int32 ChecksumInterval = 30;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int32 TickRate = 30;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int32 MaxCatchUp = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int32 SimVersion = 0;

	// Seeds the simulation, so it is the same on every peer
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int64 Seed = 0;

	// Whether the values can run a game
	[[nodiscard]] bool IsValid() const { return PlayerCount >= 1 && PlayerCount <= 0xffff && InputDelay >= 0 && ChecksumInterval >= 1 && TickRate >= 1 && MaxCatchUp >= 1; }

	[[nodiscard]] DFSim::FLockstepConfig ToConfig(uint16 LocalPlayer) const
	{
		DFSim::FLockstepConfig Config;
		Config.PlayerCount = static_cast<uint16>(PlayerCount);
		Config.LocalPlayer = LocalPlayer;
		Config.InputDelay = static_cast<uint32>(InputDelay);
		Config.ChecksumInterval = static_cast<uint32>(ChecksumInterval);
		Config.TickRate = static_cast<uint32>(TickRate);
		Config.MaxCatchUp = static_cast<uint32>(MaxCatchUp);
		Config.SimVersion = static_cast<uint32>(SimVersion);
		Config.Seed = static_cast<uint64>(Seed);
		return Config;
	}
};
