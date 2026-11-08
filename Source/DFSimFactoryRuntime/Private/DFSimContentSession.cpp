// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimContentSession.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"

#include "DFSimArtPackage.h"
#include "DFSimContentAssets.h"
#include "DFSimContentCompiler.h"
#include "DFSimLog.h"
#include "DFSimModBundle.h"
#include "DFSimNetworkSubsystem.h"
#include "DFSimSessionParams.h"
#include "Factory/FactorySimulation.h"
#include "Replay/Replay.h"
#include "Snapshot/Snapshot.h"

namespace DFSimContent
{
	FString PackIdToString(uint64 PackId)
	{
		return FString::Printf(TEXT("%016llx"), PackId);
	}

	bool ParsePackId(const FString& Text, uint64& OutPackId)
	{
		if (Text.Len() != 16)
		{
			return false;
		}
		for (const TCHAR Digit : Text)
		{
			if (!FChar::IsHexDigit(Digit))
			{
				return false;
			}
		}
		OutPackId = FCString::Strtoui64(*Text, nullptr, 16);
		return true;
	}

	bool ParsePackIds(const FString& List, TArray<uint64>& OutPackIds, FString& OutError)
	{
		OutPackIds.Reset();
		TArray<FString> Parts;
		List.ParseIntoArray(Parts, TEXT(","), true);
		for (const FString& Part : Parts)
		{
			uint64 PackId = 0;
			if (!ParsePackId(Part.TrimStartAndEnd(), PackId))
			{
				OutError = FString::Printf(TEXT("\"%s\" is not a pack id: 16 hex digits are expected"), *Part);
				OutPackIds.Reset();
				return false;
			}
			OutPackIds.Add(PackId);
		}
		return true;
	}

	namespace
	{
		TSet<uint64>& Hidden()
		{
			static TSet<uint64> Set;
			return Set;
		}
	} // namespace

	void SetModHidden(uint64 PackId, bool bHidden)
	{
		if (bHidden)
		{
			Hidden().Add(PackId);
		}
		else
		{
			Hidden().Remove(PackId);
		}
	}

	void ListModPacks(TArray<FModInfo>& OutMods)
	{
		OutMods.Reset();
		IAssetRegistry& Registry = IAssetRegistry::GetChecked();
		Registry.SearchAllAssets(true);
		TArray<FAssetData> Assets;
		Registry.GetAssetsByClass(UDFSimContentPack::StaticClass()->GetClassPathName(), Assets);
		for (const FAssetData& Data : Assets)
		{
			FString Value;
			uint64 PackId = 0;
			if (Data.GetTagValue(UDFSimContentPack::PackIdTag, Value) && ParsePackId(Value, PackId) && PackId != 0 && !Hidden().Contains(PackId))
			{
				FModInfo& Info = OutMods.AddDefaulted_GetRef();
				Info.PackId = PackId;
				Info.Name = Data.AssetName.ToString();
			}
		}
		OutMods.Sort([](const FModInfo& A, const FModInfo& B) { return A.Name == B.Name ? A.PackId < B.PackId : A.Name < B.Name; });
	}

	const UDFSimContentPack* FindModPack(uint64 PackId)
	{
		if (Hidden().Contains(PackId))
		{
			return FindFetchedMod(PackId);
		}
		IAssetRegistry& Registry = IAssetRegistry::GetChecked();
		const FString Wanted = PackIdToString(PackId);
		const auto Find = [&]() -> const UDFSimContentPack* {
			TArray<FAssetData> Assets;
			Registry.GetAssetsByClass(UDFSimContentPack::StaticClass()->GetClassPathName(), Assets);
			for (const FAssetData& Data : Assets)
			{
				FString Value;
				if (Data.GetTagValue(UDFSimContentPack::PackIdTag, Value) && Value == Wanted)
				{
					return Cast<UDFSimContentPack>(Data.GetAsset());
				}
			}
			return nullptr;
		};
		if (const UDFSimContentPack* Found = Find())
		{
			return Found;
		}
		// The registry scans the project's assets in the background when the game starts, and the first session may begin before it has: look once more with
		// everything scanned (a cooked game has its registry already, so this changes nothing there)
		Registry.SearchAllAssets(true);
		const UDFSimContentPack* Installed = Find();
		return Installed != nullptr ? Installed : FindFetchedMod(PackId);
	}

	bool BuildContent(TConstArrayView<uint64> Mods, DFSim::FContent& OutContent, FString& OutError)
	{
		OutContent = DFSim::FContent();
		const UDFSimContentPack* Base = LoadObject<UDFSimContentPack>(nullptr, BasePackPath);
		if (Base == nullptr)
		{
			OutError = FString::Printf(TEXT("the base game's pack %s could not be loaded"), BasePackPath);
			return false;
		}
		TArray<const UDFSimContentPack*> Packs;
		Packs.Add(Base);
		FString Missing;
		for (const uint64 PackId : Mods)
		{
			if (PackId == 0)
			{
				OutError = TEXT("a mod cannot have the pack id 0, which is the base game's");
				return false;
			}
			const UDFSimContentPack* Mod = FindModPack(PackId);
			if (Mod == nullptr || Mod->PackId != PackId)
			{
				Missing += (Missing.IsEmpty() ? TEXT("") : TEXT(", ")) + PackIdToString(PackId);
				continue;
			}
			Packs.Add(Mod);
		}
		if (!Missing.IsEmpty())
		{
			OutError = FString::Printf(TEXT("missing mods: no content pack with the pack id %s"), *Missing);
			return false;
		}
		return Compile(Packs, OutContent, OutError);
	}

	bool SetUpSession(FDFSimSessionParams& Params, TConstArrayView<uint64> Mods, FString& OutError)
	{
		DFSim::FContent Content;
		if (!BuildContent(Mods, Content, OutError))
		{
			return false;
		}
		Params.ContentPacks.Reset();
		for (const uint64 PackId : Mods)
		{
			Params.ContentPacks.Add(static_cast<int64>(PackId));
		}
		Params.ContentHash = static_cast<int64>(Content.Hash());
		return true;
	}

	bool BuildSessionContent(const FDFSimSessionParams& Params, DFSim::FContent& OutContent, FString& OutError)
	{
		TArray<uint64> Mods;
		for (const int64 PackId : Params.ContentPacks)
		{
			Mods.Add(static_cast<uint64>(PackId));
		}
		if (!BuildContent(Mods, OutContent, OutError))
		{
			return false;
		}
		const uint64 Wanted = static_cast<uint64>(Params.ContentHash);
		if (Wanted != 0 && OutContent.Hash() != Wanted)
		{
			OutError = FString::Printf(TEXT("the content is not the host's: its table has the hash %016llx, the host's %016llx (another version of a mod?)"), OutContent.Hash(), Wanted);
			OutContent = DFSim::FContent();
			return false;
		}
		return true;
	}

	TUniquePtr<DFSim::ISimulation> MakeSessionSimulation(const FDFSimSessionParams& Params)
	{
		// No mods: the base content, compiled once and kept
		if (Params.ContentPacks.IsEmpty() && Params.ContentHash == 0)
		{
			return MakeUnique<DFSim::FFactorySimulation>(static_cast<uint64>(Params.Seed), GetBaseContent());
		}
		DFSim::FContent Content;
		FString Error;
		if (!BuildSessionContent(Params, Content, Error))
		{
			UE_LOG(LogDFSim, Error, TEXT("Cannot play this game: %s"), *Error);
			return nullptr;
		}
		return MakeUnique<DFSim::FFactorySimulation>(static_cast<uint64>(Params.Seed), Content);
	}

	void SetUpNetwork(UDFSimNetworkSubsystem& Network)
	{
		FString Hide;
		if (FParse::Value(FCommandLine::Get(), TEXT("DFSimHideMods="), Hide))
		{
			TArray<uint64> PackIds;
			FString Error;
			if (ParsePackIds(Hide, PackIds, Error))
			{
				for (const uint64 PackId : PackIds)
				{
					SetModHidden(PackId, true);
				}
			}
			else
			{
				UE_LOG(LogDFSim, Error, TEXT("-DFSimHideMods: %s"), *Error);
			}
		}

		Network.SetSimulationFactory([](const FDFSimSessionParams& Params) { return MakeSessionSimulation(Params); });
		Network.SetContentTransfer(
			[](const FDFSimSessionParams& Params) {
				TArray<int64> Missing;
				for (const int64 PackId : Params.ContentPacks)
				{
					if (FindModPack(static_cast<uint64>(PackId)) == nullptr)
					{
						Missing.Add(PackId);
					}
				}
				return Missing;
			},
			[](const FDFSimSessionParams& Params, int64 ContentId, TArray<uint8>& OutBytes) {
				// What a peer may ask for is what this game names: the mods of the game, and the art packages of those mods
				if (!Params.ContentPacks.Contains(ContentId))
				{
					const bool bArt = Params.ContentPacks.ContainsByPredicate([ContentId](int64 PackId) { return FindArtPackage(static_cast<uint64>(PackId)) == static_cast<uint64>(ContentId); });
					return bArt && ReadArtPackage(static_cast<uint64>(ContentId), OutBytes);
				}
				const int64 PackId = ContentId;
				const UDFSimContentPack* Pack = FindModPack(static_cast<uint64>(PackId));
				FString Error;
				if (Pack == nullptr || !WriteModBundle(*Pack, OutBytes, Error))
				{
					UE_LOG(LogDFSim, Warning, TEXT("Cannot give the mod %s: %s"), *PackIdToString(static_cast<uint64>(PackId)), Pack == nullptr ? TEXT("it is not here") : *Error);
					return false;
				}
				return true;
			},
			[](int64 ContentId, TConstArrayView<uint8> Bytes, TArray<int64>& OutMore, FString& OutError) {
				const uint64 Id = static_cast<uint64>(ContentId);
				if (IsArtExpected(Id))
				{
					return StoreArtPackage(Id, Bytes, OutError);
				}
				if (!StoreFetchedMod(Id, Bytes, OutError))
				{
					return false;
				}
				// The mod's art is a piece of content of its own, asked for if it is not here already. A package that cannot be had leaves the mod as blocks
				const uint64 Art = ExpectedArtOf(Id);
				if (Art != 0 && !HasArt(Art))
				{
					OutMore.Add(static_cast<int64>(Art));
				}
				return true;
			});
	}

	namespace
	{
		TUniquePtr<DFSim::FFactorySimulation> MakeForPacks(const TArray<uint64>& Packs, uint64 Seed)
		{
			DFSim::FContent Content;
			FString Error;
			if (!BuildContent(Packs, Content, Error))
			{
				UE_LOG(LogDFSim, Error, TEXT("Cannot load this game: %s"), *Error);
				return nullptr;
			}
			return MakeUnique<DFSim::FFactorySimulation>(Seed, Content);
		}
	} // namespace

	TUniquePtr<DFSim::ISimulation> MakeReplaySimulation(const DFSim::FReplay& Replay)
	{
		return MakeForPacks(Replay.ContentPacks, Replay.Seed);
	}

	TUniquePtr<DFSim::ISimulation> MakeSnapshotSimulation(const DFSim::FSnapshot& Snapshot, uint64 Seed, uint32 SimVersion)
	{
		TUniquePtr<DFSim::FFactorySimulation> Sim = MakeForPacks(Snapshot.ContentPacks, Seed);
		if (Sim.IsValid() && !Snapshot.Restore(*Sim, SimVersion))
		{
			UE_LOG(LogDFSim, Error, TEXT("Cannot load this game: the saved state does not load into the content of its mods (another version of a mod?)"));
			return nullptr;
		}
		return Sim;
	}
} // namespace DFSimContent
