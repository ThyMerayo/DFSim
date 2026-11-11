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

	// How many seats the game has, the host's included
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int32 PlayerCount = 2;

	// How many players the game waits for before it starts, the host included; zero means all of them. The other
	// seats are empty, played by nobody, until a player joins late; see UDFSimNetworkSubsystem.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int32 MinPlayers = 0;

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

	// The pack ids of the mods the game uses, besides the base game. The game decides what they mean (the factory game finds the packs by these ids), and every
	// peer must have them. Pack ids are 64 bits, held here as the same bits in a signed number.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	TArray<int64> ContentPacks;

	// The hash of the content the host built from the base game and those mods, 0 when the game does not say. A peer that builds another table cannot play the
	// game: it would desync at once, so it is told why instead.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int64 ContentHash = 0;

	// The hash of the terrain the game is played on (DFSim::FTerrain::Hash), 0 for the terrain the seed makes. The game finds the terrain asset by it, and a peer
	// that does not have that terrain cannot play the game. The 64 bits are held as the same bits in a signed number.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DFSim")
	int64 TerrainHash = 0;

	// Whether the values can run a game
	[[nodiscard]] bool IsValid() const
	{
		return PlayerCount >= 1 && PlayerCount <= 0xffff && MinPlayers >= 0 && MinPlayers <= PlayerCount && InputDelay >= 0 && ChecksumInterval >= 1 && TickRate >= 1 && MaxCatchUp >= 1;
	}

	// How many players must have joined for the game to start
	[[nodiscard]] int32 PlayersToStart() const { return MinPlayers > 0 ? MinPlayers : PlayerCount; }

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
