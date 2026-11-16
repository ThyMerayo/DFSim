// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimModBundle.h"

#include "Engine/StaticMesh.h"
#include "Internationalization/Text.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#include "DFSimArtPackage.h"
#include "DFSimContentAssets.h"
#include "DFSimContentCompiler.h"
#include "DFSimContentSession.h"
#include "DFSimLog.h"
#include "Factory/FactoryContent.h"
#include "Replay/ByteStream.h"

namespace DFSimContent
{
	namespace
	{
		constexpr uint32 Magic = 0x424d4644; // "DFMB" in the bytes
		constexpr uint8 Version = 5;

		// The most a bundle may hold of anything, so that a count that is a lie is refused before anything is made of it
		constexpr int32 MaxItems = 4096;
		constexpr int32 MaxRecipes = 4096;
		constexpr int32 MaxStructures = 4096;
		constexpr int32 MaxLines = 16;
		constexpr int32 MaxNameChars = 128;
		constexpr int32 MaxNameBytes = MaxNameChars * 4;
		constexpr int32 MaxPathChars = 256;

		// What a bundle holds, as it is read, before any asset is made of it
		struct FLine
		{
			uint64 Pack = 0;
			int32 Item = 0;
			int32 Amount = 0;
		};

		struct FRecipeData
		{
			int32 Ticks = 0;
			TArray<FLine> Inputs;
			TArray<FLine> Outputs;
		};

		struct FItemData
		{
			int32 Id = 0;
			int32 StackSize = 0;
			FString Name;
		};

		struct FPortData
		{
			uint8 X = 0;
			uint8 Y = 0;
			uint8 Level = 0;
			uint8 Direction = 0;
			bool bOutput = false;
		};

		struct FStructureData
		{
			int32 Id = 0;
			bool bRequiresOre = false;
			int32 Width = 1;
			int32 Depth = 1;
			int32 Height = 1;
			bool bSurface = false;
			bool bHanging = false;
			TArray<FPortData> Ports;
			int32 Recipe = INDEX_NONE;
			int32 InputSlots = 0;
			int32 InputLimit = 0;
			int32 OutputLimit = 0;
			int32 HandOnInterval = 0;
			FString Name;

			// The art, as the paths of the assets (empty for none): they are loaded from the art package, or from what is installed
			FString MeshPath;
			FString MaterialPath;
		};

		struct FBundleData
		{
			uint64 PackId = 0;

			// The hash of the art package of the mod, 0 for none
			uint64 ArtHash = 0;
			TArray<FItemData> Items;
			TArray<FRecipeData> Recipes;
			TArray<FStructureData> Structures;
		};

		void WriteText(DFSim::FByteWriter& Writer, const FText& Text)
		{
			const FTCHARToUTF8 Utf8(*Text.ToString().Left(MaxNameChars));
			Writer.WriteU16(static_cast<uint16>(Utf8.Length()));
			for (int32 Index = 0; Index < Utf8.Length(); ++Index)
			{
				Writer.WriteU8(static_cast<uint8>(Utf8.Get()[Index]));
			}
		}

		FString ReadText(DFSim::FByteReader& Reader)
		{
			const int32 Length = Reader.ReadU16();
			if (Length > MaxNameBytes || Length > Reader.Remaining())
			{
				Reader.bFailed = true;
				return FString();
			}
			const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Reader.Data + Reader.Pos), Length);
			Reader.Pos += Length;
			return FString(Text.Length(), Text.Get());
		}

		void WritePath(DFSim::FByteWriter& Writer, const FString& Path)
		{
			const FTCHARToUTF8 Utf8(*Path);
			Writer.WriteU16(static_cast<uint16>(Utf8.Length()));
			for (int32 Index = 0; Index < Utf8.Length(); ++Index)
			{
				Writer.WriteU8(static_cast<uint8>(Utf8.Get()[Index]));
			}
		}

		// A path that is not one a structure may name is read as a failure
		bool ReadPath(DFSim::FByteReader& Reader, FString& OutPath)
		{
			const int32 Length = Reader.ReadU16();
			if (Length > MaxPathChars || Length > Reader.Remaining())
			{
				return false;
			}
			const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Reader.Data + Reader.Pos), Length);
			Reader.Pos += Length;
			OutPath = FString(Text.Length(), Text.Get());
			return OutPath.IsEmpty() || IsArtPathAllowed(OutPath);
		}

		bool Holds(const UDFSimContentPack& Pack, const UDFSimItemDef& Item)
		{
			return Pack.Items.ContainsByPredicate([&Item](const TObjectPtr<UDFSimItemDef>& Own) { return Own.Get() == &Item; });
		}

		// The pack an item belongs to: the pack being sent, the base game, or another mod
		bool OwnerOf(const UDFSimContentPack& Own, const UDFSimItemDef& Item, uint64& OutPack)
		{
			if (Holds(Own, Item))
			{
				OutPack = Own.PackId;
				return true;
			}
			const UDFSimContentPack* Base = LoadObject<UDFSimContentPack>(nullptr, BasePackPath);
			if (Base != nullptr && Holds(*Base, Item))
			{
				OutPack = Base->PackId;
				return true;
			}
			TArray<FModInfo> Mods;
			ListModPacks(Mods);
			for (const FModInfo& Info : Mods)
			{
				const UDFSimContentPack* Other = Info.PackId != Own.PackId ? FindModPack(Info.PackId) : nullptr;
				if (Other != nullptr && Holds(*Other, Item))
				{
					OutPack = Other->PackId;
					return true;
				}
			}
			return false;
		}

		bool WriteLines(DFSim::FByteWriter& Writer, const UDFSimContentPack& Pack, const UDFSimRecipeDef& Recipe, const TArray<FDFSimRecipeLine>& Lines, FString& OutError)
		{
			Writer.WriteU8(static_cast<uint8>(Lines.Num()));
			for (const FDFSimRecipeLine& Line : Lines)
			{
				uint64 Owner = 0;
				if (Line.Item == nullptr || !OwnerOf(Pack, *Line.Item, Owner))
				{
					OutError = FString::Printf(TEXT("%s: an item of a line is empty or is in no pack that can be found"), *Recipe.GetPathName());
					return false;
				}
				Writer.WriteU64(Owner);
				Writer.WriteI32(Line.Item->Id);
				Writer.WriteI32(Line.Amount);
			}
			return true;
		}

		bool ReadLines(DFSim::FByteReader& Reader, TArray<FLine>& OutLines)
		{
			const int32 Count = Reader.ReadU8();
			if (Count > MaxLines)
			{
				return false;
			}
			for (int32 Index = 0; Index < Count && !Reader.bFailed; ++Index)
			{
				FLine& Line = OutLines.AddDefaulted_GetRef();
				Line.Pack = Reader.ReadU64();
				Line.Item = Reader.ReadI32();
				Line.Amount = Reader.ReadI32();
			}
			return !Reader.bFailed;
		}

		bool Read(TConstArrayView<uint8> Bytes, uint64 PackId, FBundleData& OutData, FString& OutError)
		{
			DFSim::FByteReader Reader(Bytes.GetData(), Bytes.Num());
			const auto Fail = [&](const TCHAR* Reason) {
				OutError = Reason;
				return false;
			};
			if (Reader.ReadU32() != Magic || Reader.ReadU8() != Version)
			{
				return Fail(TEXT("not a mod bundle of this version"));
			}
			OutData.PackId = Reader.ReadU64();
			if (OutData.PackId == 0 || OutData.PackId != PackId)
			{
				return Fail(TEXT("the bundle is of another pack than the one asked for"));
			}

			const uint32 NumItems = Reader.ReadU32();
			if (NumItems > static_cast<uint32>(MaxItems))
			{
				return Fail(TEXT("too many items"));
			}
			for (uint32 Index = 0; Index < NumItems && !Reader.bFailed; ++Index)
			{
				FItemData& Item = OutData.Items.AddDefaulted_GetRef();
				Item.Id = Reader.ReadI32();
				Item.StackSize = Reader.ReadI32();
				Item.Name = ReadText(Reader);
			}

			const uint32 NumRecipes = Reader.ReadU32();
			if (NumRecipes > static_cast<uint32>(MaxRecipes))
			{
				return Fail(TEXT("too many recipes"));
			}
			for (uint32 Index = 0; Index < NumRecipes && !Reader.bFailed; ++Index)
			{
				FRecipeData& Recipe = OutData.Recipes.AddDefaulted_GetRef();
				Recipe.Ticks = Reader.ReadI32();
				if (!ReadLines(Reader, Recipe.Inputs) || !ReadLines(Reader, Recipe.Outputs))
				{
					return Fail(TEXT("a recipe is damaged or has too many lines"));
				}
			}

			const uint32 NumStructures = Reader.ReadU32();
			if (NumStructures > static_cast<uint32>(MaxStructures))
			{
				return Fail(TEXT("too many structures"));
			}
			for (uint32 Index = 0; Index < NumStructures && !Reader.bFailed; ++Index)
			{
				FStructureData& Structure = OutData.Structures.AddDefaulted_GetRef();
				Structure.Id = Reader.ReadI32();
				Structure.bRequiresOre = Reader.ReadU8() != 0;
				Structure.Width = Reader.ReadU8();
				Structure.Depth = Reader.ReadU8();
				Structure.Height = Reader.ReadU8();
				Structure.bSurface = Reader.ReadU8() != 0;
				Structure.bHanging = Reader.ReadU8() != 0;
				const int32 NumPorts = Reader.ReadU8();
				if (NumPorts > DFSim::MaxPorts)
				{
					return Fail(TEXT("a structure has more ports than a structure may"));
				}
				for (int32 Port = 0; Port < NumPorts && !Reader.bFailed; ++Port)
				{
					FPortData& Made = Structure.Ports.AddDefaulted_GetRef();
					Made.X = Reader.ReadU8();
					Made.Y = Reader.ReadU8();
					Made.Level = Reader.ReadU8();
					Made.Direction = Reader.ReadU8();
					Made.bOutput = Reader.ReadU8() != 0;
				}
				Structure.Recipe = Reader.ReadI32();
				Structure.InputSlots = Reader.ReadI32();
				Structure.InputLimit = Reader.ReadI32();
				Structure.OutputLimit = Reader.ReadI32();
				Structure.HandOnInterval = Reader.ReadI32();
				Structure.Name = ReadText(Reader);
				if (!ReadPath(Reader, Structure.MeshPath) || !ReadPath(Reader, Structure.MaterialPath))
				{
					return Fail(TEXT("a structure names art that a structure may not"));
				}
				if (Structure.Recipe < INDEX_NONE || Structure.Recipe >= OutData.Recipes.Num())
				{
					return Fail(TEXT("a structure works a recipe that is not in the bundle"));
				}
			}
			OutData.ArtHash = Reader.ReadU64();
			if (Reader.bFailed || Reader.Remaining() != 0)
			{
				return Fail(TEXT("the bundle is cut short or has bytes after its end"));
			}
			return true;
		}

		// A fetched pack. The items are made when it is stored; the recipes and structures when the pack is first asked for, because they may refer to the items of
		// other fetched packs, which may arrive later
		struct FFetched
		{
			TStrongObjectPtr<UDFSimContentPack> Pack;
			TArray<TStrongObjectPtr<UDFSimRecipeDef>> Recipes;
			FBundleData Data;
			bool bComplete = false;
			bool bCompleting = false;
		};

		TMap<uint64, FFetched>& Fetched()
		{
			static TMap<uint64, FFetched> Store;
			return Store;
		}

		UDFSimItemDef* FindItem(const UDFSimContentPack& Own, uint64 PackId, int32 ItemId)
		{
			const UDFSimContentPack* Source = nullptr;
			if (PackId == Own.PackId)
			{
				Source = &Own;
			}
			else if (PackId == 0)
			{
				Source = LoadObject<UDFSimContentPack>(nullptr, BasePackPath);
			}
			else
			{
				Source = FindModPack(PackId);
			}
			if (Source == nullptr)
			{
				return nullptr;
			}
			for (const TObjectPtr<UDFSimItemDef>& Item : Source->Items)
			{
				if (Item != nullptr && Item->Id == ItemId)
				{
					return Item.Get();
				}
			}
			return nullptr;
		}

		bool MakeLines(const UDFSimContentPack& Pack, const TArray<FLine>& Lines, TArray<FDFSimRecipeLine>& OutLines, FString& OutError)
		{
			for (const FLine& Line : Lines)
			{
				UDFSimItemDef* Item = FindItem(Pack, Line.Pack, Line.Item);
				if (Item == nullptr)
				{
					OutError = FString::Printf(TEXT("a recipe uses item %d of the pack %016llx, which this peer does not have"), Line.Item, Line.Pack);
					return false;
				}
				FDFSimRecipeLine& Made = OutLines.AddDefaulted_GetRef();
				Made.Item = Item;
				Made.Amount = Line.Amount;
			}
			return true;
		}

		bool Complete(FFetched& Entry, FString& OutError)
		{
			UDFSimContentPack& Pack = *Entry.Pack;
			Entry.bCompleting = true;
			const auto Done = [&](bool bOk) {
				Entry.bCompleting = false;
				Entry.bComplete = bOk;
				if (!bOk)
				{
					Entry.Recipes.Reset();
					Pack.Structures.Reset();
				}
				return bOk;
			};

			for (const FRecipeData& Source : Entry.Data.Recipes)
			{
				UDFSimRecipeDef* Recipe = NewObject<UDFSimRecipeDef>(&Pack);
				Recipe->Ticks = Source.Ticks;
				if (!MakeLines(Pack, Source.Inputs, Recipe->Inputs, OutError) || !MakeLines(Pack, Source.Outputs, Recipe->Outputs, OutError))
				{
					return Done(false);
				}
				Entry.Recipes.Add(TStrongObjectPtr<UDFSimRecipeDef>(Recipe));
			}
			for (const FStructureData& Source : Entry.Data.Structures)
			{
				UDFSimStructureDef* Structure = NewObject<UDFSimStructureDef>(&Pack);
				Structure->Id = Source.Id;
				Structure->bRequiresOre = Source.bRequiresOre;
				Structure->Width = Source.Width;
				Structure->Depth = Source.Depth;
				Structure->Height = Source.Height;
				Structure->bSurface = Source.bSurface;
				Structure->bHanging = Source.bHanging;
				for (const FPortData& Port : Source.Ports)
				{
					FDFSimPort& Made = Structure->Ports.AddDefaulted_GetRef();
					Made.X = Port.X;
					Made.Y = Port.Y;
					Made.Level = Port.Level;
					// A direction that is none is the validation's to refuse, as a number of the box is: it is kept as it came, however the enum is spelled
					Made.Direction = static_cast<EDFSimPortDirection>(Port.Direction);
					Made.bOutput = Port.bOutput;
				}
				Structure->Machine.Recipe = Source.Recipe == INDEX_NONE ? nullptr : Entry.Recipes[Source.Recipe].Get();
				Structure->Machine.InputSlots = Source.InputSlots;
				Structure->Machine.InputLimit = Source.InputLimit;
				Structure->Machine.OutputLimit = Source.OutputLimit;
				Structure->Machine.HandOnInterval = Source.HandOnInterval;
				Structure->DisplayName = FText::FromString(Source.Name);
				// The art is named when it is to be had: the package that holds it is mounted, or the mod has none and names what is installed. If the package did not
				// come the structure is drawn as a block
				if (Entry.Data.ArtHash == 0 || HasArt(Entry.Data.ArtHash))
				{
					Structure->Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Source.MeshPath));
					Structure->Material = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(Source.MaterialPath));
				}
				Pack.Structures.Add(Structure);
			}
			return Done(true);
		}
	} // namespace

	bool WriteModBundle(const UDFSimContentPack& Pack, TArray<uint8>& OutBytes, FString& OutError)
	{
		OutBytes.Reset();
		DFSim::FByteWriter Writer;
		Writer.WriteU32(Magic);
		Writer.WriteU8(Version);
		Writer.WriteU64(Pack.PackId);

		Writer.WriteU32(static_cast<uint32>(Pack.Items.Num()));
		for (const TObjectPtr<UDFSimItemDef>& Item : Pack.Items)
		{
			if (Item == nullptr)
			{
				OutError = FString::Printf(TEXT("%s: an item of the pack is empty"), *Pack.GetPathName());
				return false;
			}
			Writer.WriteI32(Item->Id);
			Writer.WriteI32(Item->StackSize);
			WriteText(Writer, Item->DisplayName);
		}

		// The recipes the structures work, once each, in the order they are first used: two structures that work one recipe asset keep working one recipe
		TArray<const UDFSimRecipeDef*> Recipes;
		for (const TObjectPtr<UDFSimStructureDef>& Structure : Pack.Structures)
		{
			if (Structure == nullptr)
			{
				OutError = FString::Printf(TEXT("%s: a structure of the pack is empty"), *Pack.GetPathName());
				return false;
			}
			if (Structure->Machine.Recipe != nullptr)
			{
				Recipes.AddUnique(Structure->Machine.Recipe.Get());
			}
		}
		Writer.WriteU32(static_cast<uint32>(Recipes.Num()));
		for (const UDFSimRecipeDef* Recipe : Recipes)
		{
			Writer.WriteI32(Recipe->Ticks);
			if (!WriteLines(Writer, Pack, *Recipe, Recipe->Inputs, OutError) || !WriteLines(Writer, Pack, *Recipe, Recipe->Outputs, OutError))
			{
				return false;
			}
		}

		Writer.WriteU32(static_cast<uint32>(Pack.Structures.Num()));
		for (const TObjectPtr<UDFSimStructureDef>& Structure : Pack.Structures)
		{
			const FDFSimMachine& Machine = Structure->Machine;
			Writer.WriteI32(Structure->Id);
			Writer.WriteU8(Structure->bRequiresOre ? 1 : 0);
			Writer.WriteU8(static_cast<uint8>(FMath::Clamp(Structure->Width, 0, 255)));
			Writer.WriteU8(static_cast<uint8>(FMath::Clamp(Structure->Depth, 0, 255)));
			Writer.WriteU8(static_cast<uint8>(FMath::Clamp(Structure->Height, 0, 255)));
			Writer.WriteU8(Structure->bSurface ? 1 : 0);
			Writer.WriteU8(Structure->bHanging ? 1 : 0);
			Writer.WriteU8(static_cast<uint8>(FMath::Min(Structure->Ports.Num(), DFSim::MaxPorts)));
			for (int32 Port = 0; Port < Structure->Ports.Num() && Port < DFSim::MaxPorts; ++Port)
			{
				const FDFSimPort& Source = Structure->Ports[Port];
				Writer.WriteU8(static_cast<uint8>(FMath::Clamp(Source.X, 0, 255)));
				Writer.WriteU8(static_cast<uint8>(FMath::Clamp(Source.Y, 0, 255)));
				Writer.WriteU8(static_cast<uint8>(FMath::Clamp(Source.Level, 0, 255)));
				Writer.WriteU8(static_cast<uint8>(Source.Direction));
				Writer.WriteU8(Source.bOutput ? 1 : 0);
			}
			Writer.WriteI32(Machine.Recipe != nullptr ? Recipes.IndexOfByKey(Machine.Recipe.Get()) : INDEX_NONE);
			Writer.WriteI32(Machine.InputSlots);
			Writer.WriteI32(Machine.InputLimit);
			Writer.WriteI32(Machine.OutputLimit);
			Writer.WriteI32(Machine.HandOnInterval);
			WriteText(Writer, Structure->DisplayName);
			WritePath(Writer, Structure->Mesh.IsNull() ? FString() : Structure->Mesh.ToString());
			WritePath(Writer, Structure->Material.IsNull() ? FString() : Structure->Material.ToString());
		}
		Writer.WriteU64(FindArtPackage(Pack.PackId));

		if (Writer.Bytes.Num() > MaxModBundleBytes)
		{
			OutError = FString::Printf(TEXT("%s: the bundle is %d bytes, over the limit of %d"), *Pack.GetPathName(), Writer.Bytes.Num(), MaxModBundleBytes);
			return false;
		}
		OutBytes = MoveTemp(Writer.Bytes);
		return true;
	}

	bool StoreFetchedMod(uint64 PackId, TConstArrayView<uint8> Bytes, FString& OutError)
	{
		FBundleData Data;
		if (Bytes.Num() > MaxModBundleBytes || !Read(Bytes, PackId, Data, OutError))
		{
			return false;
		}

		FFetched Entry;
		Entry.Pack = TStrongObjectPtr<UDFSimContentPack>(NewObject<UDFSimContentPack>(GetTransientPackage()));
		Entry.Pack->PackId = PackId;
		for (const FItemData& Source : Data.Items)
		{
			UDFSimItemDef* Item = NewObject<UDFSimItemDef>(Entry.Pack.Get());
			Item->Id = Source.Id;
			Item->StackSize = Source.StackSize;
			Item->DisplayName = FText::FromString(Source.Name);
			Entry.Pack->Items.Add(Item);
		}
		if (Data.ArtHash != 0)
		{
			ExpectArt(PackId, Data.ArtHash);
		}
		Entry.Data = MoveTemp(Data);
		Fetched().Add(PackId, MoveTemp(Entry));
		return true;
	}

	const UDFSimContentPack* FindFetchedMod(uint64 PackId)
	{
		FFetched* Entry = Fetched().Find(PackId);
		if (Entry == nullptr)
		{
			return nullptr;
		}
		// Another pack's recipe refers to an item of this one while this one is being completed: its items are there already
		if (Entry->bCompleting)
		{
			return Entry->Pack.Get();
		}
		if (!Entry->bComplete)
		{
			FString Error;
			if (!Complete(*Entry, Error))
			{
				UE_LOG(LogDFSim, Error, TEXT("The fetched mod %s cannot be used: %s"), *PackIdToString(PackId), *Error);
				return nullptr;
			}
		}
		return Entry->Pack.Get();
	}

	void ForgetFetchedMods()
	{
		Fetched().Reset();
		ForgetArt();
	}
} // namespace DFSimContent
