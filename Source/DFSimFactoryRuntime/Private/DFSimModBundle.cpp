// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimModBundle.h"

#include "Engine/StaticMesh.h"
#include "Internationalization/Text.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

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
		constexpr uint8 Version = 2;

		// The most a bundle may hold of anything, so that a count that is a lie is refused before anything is made of it
		constexpr int32 MaxItems = 4096;
		constexpr int32 MaxRecipes = 4096;
		constexpr int32 MaxStructures = 4096;
		constexpr int32 MaxLines = 16;
		constexpr int32 MaxNameChars = 128;
		constexpr int32 MaxNameBytes = MaxNameChars * 4;
		constexpr int32 MaxMeshVertices = 16384;
		constexpr float MaxMeshExtent = 10000.0f;

		// The material every fetched mesh is drawn with: the base game's, which shows the vertex colors. A mesh with any other material is drawn with this one
		// by a peer that fetched it
		const TCHAR* const MeshMaterialPath = TEXT("/DFSim/Base/Materials/M_BaseVertexColor.M_BaseVertexColor");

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

		// The shape of a structure: triangles of three vertices each, each with a color. Nothing else of a mesh is sent (no normals, no UVs, no materials)
		struct FMeshData
		{
			TArray<FVector3f> Positions;
			TArray<FColor> Colors;
			TArray<uint16> Indices;
		};

		struct FStructureData
		{
			int32 Id = 0;
			bool bRequiresOre = false;
			int32 Recipe = INDEX_NONE;
			int32 InputSlots = 0;
			int32 InputLimit = 0;
			int32 OutputLimit = 0;
			int32 HandOnInterval = 0;
			FString Name;
			FMeshData Mesh;
		};

		struct FBundleData
		{
			uint64 PackId = 0;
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

		// What the shape of a mesh is, from its first level of detail. False, with the reason, when the engine has not kept it on the CPU (a mesh needs Allow CPU
		// Access to be sent from a game that is packaged) or it is too big to send
		bool GetShape(const UStaticMesh& Mesh, FMeshData& OutShape, FString& OutWhy)
		{
			const FStaticMeshRenderData* RenderData = Mesh.GetRenderData();
			if (RenderData == nullptr || RenderData->LODResources.IsEmpty())
			{
				OutWhy = TEXT("it has no render data");
				return false;
			}
			const FStaticMeshLODResources& Lod = RenderData->LODResources[0];
			const FPositionVertexBuffer& Positions = Lod.VertexBuffers.PositionVertexBuffer;
			const FColorVertexBuffer& Colors = Lod.VertexBuffers.ColorVertexBuffer;
			const int32 NumVertices = static_cast<int32>(Positions.GetNumVertices());
			if (!Positions.GetAllowCPUAccess() || !Lod.IndexBuffer.GetAllowCPUAccess())
			{
				OutWhy = TEXT("it does not allow CPU access");
				return false;
			}
			if (NumVertices == 0 || NumVertices > MaxMeshVertices)
			{
				OutWhy = TEXT("it has no vertices or too many");
				return false;
			}
			TArray<uint32> Indices;
			Lod.IndexBuffer.GetCopy(Indices);
			if (Indices.IsEmpty() || Indices.Num() % 3 != 0 || Indices.Num() > 3 * MaxMeshVertices)
			{
				OutWhy = TEXT("it has no triangles or too many");
				return false;
			}
			const bool bColored = Colors.GetAllowCPUAccess() && static_cast<int32>(Colors.GetNumVertices()) == NumVertices;
			for (int32 Vertex = 0; Vertex < NumVertices; ++Vertex)
			{
				OutShape.Positions.Add(Positions.VertexPosition(Vertex));
				OutShape.Colors.Add(bColored ? Colors.VertexColor(Vertex) : FColor::White);
			}
			for (const uint32 Index : Indices)
			{
				OutShape.Indices.Add(static_cast<uint16>(Index));
			}
			return true;
		}

		void WriteShape(DFSim::FByteWriter& Writer, const FMeshData& Shape)
		{
			Writer.WriteU32(static_cast<uint32>(Shape.Positions.Num()));
			for (int32 Vertex = 0; Vertex < Shape.Positions.Num(); ++Vertex)
			{
				uint32 Bits[3];
				FMemory::Memcpy(Bits, &Shape.Positions[Vertex], sizeof(Bits));
				Writer.WriteU32(Bits[0]);
				Writer.WriteU32(Bits[1]);
				Writer.WriteU32(Bits[2]);
				Writer.WriteU8(Shape.Colors[Vertex].R);
				Writer.WriteU8(Shape.Colors[Vertex].G);
				Writer.WriteU8(Shape.Colors[Vertex].B);
				Writer.WriteU8(Shape.Colors[Vertex].A);
			}
			Writer.WriteU32(static_cast<uint32>(Shape.Indices.Num()));
			for (const uint16 Index : Shape.Indices)
			{
				Writer.WriteU16(Index);
			}
		}

		// A shape that is not good is refused whole: the numbers are finite and not far, the triangles whole, and every index is of a vertex
		bool ReadShape(DFSim::FByteReader& Reader, FMeshData& OutShape)
		{
			const uint32 NumVertices = Reader.ReadU32();
			if (NumVertices == 0 || NumVertices > static_cast<uint32>(MaxMeshVertices) || NumVertices * 16 > static_cast<uint32>(Reader.Remaining()))
			{
				return false;
			}
			for (uint32 Vertex = 0; Vertex < NumVertices; ++Vertex)
			{
				FVector3f Position;
				uint32 Bits[3] = { Reader.ReadU32(), Reader.ReadU32(), Reader.ReadU32() };
				FMemory::Memcpy(&Position, Bits, sizeof(Bits));
				if (!FMath::IsFinite(Position.X) || !FMath::IsFinite(Position.Y) || !FMath::IsFinite(Position.Z) || Position.GetAbsMax() > MaxMeshExtent)
				{
					return false;
				}
				OutShape.Positions.Add(Position);
				FColor& Color = OutShape.Colors.AddDefaulted_GetRef();
				Color.R = Reader.ReadU8();
				Color.G = Reader.ReadU8();
				Color.B = Reader.ReadU8();
				Color.A = Reader.ReadU8();
			}
			const uint32 NumIndices = Reader.ReadU32();
			if (NumIndices == 0 || NumIndices % 3 != 0 || NumIndices > static_cast<uint32>(3 * MaxMeshVertices) || NumIndices * 2 > static_cast<uint32>(Reader.Remaining()))
			{
				return false;
			}
			for (uint32 Index = 0; Index < NumIndices; ++Index)
			{
				const uint16 Value = Reader.ReadU16();
				if (Value >= NumVertices)
				{
					return false;
				}
				OutShape.Indices.Add(Value);
			}
			return !Reader.bFailed;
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
				Structure.Recipe = Reader.ReadI32();
				Structure.InputSlots = Reader.ReadI32();
				Structure.InputLimit = Reader.ReadI32();
				Structure.OutputLimit = Reader.ReadI32();
				Structure.HandOnInterval = Reader.ReadI32();
				Structure.Name = ReadText(Reader);
				if (Reader.ReadU8() != 0 && !ReadShape(Reader, Structure.Mesh))
				{
					return Fail(TEXT("a mesh is damaged or out of bounds"));
				}
				if (Structure.Recipe < INDEX_NONE || Structure.Recipe >= OutData.Recipes.Num())
				{
					return Fail(TEXT("a structure works a recipe that is not in the bundle"));
				}
			}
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
			TArray<TStrongObjectPtr<UStaticMesh>> Meshes;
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

		// A static mesh of a shape, flat shaded: each triangle has its own vertices and the normal of its face
		UStaticMesh* MakeMesh(UObject& Outer, const FMeshData& Shape, UMaterialInterface* Material)
		{
			FMeshDescription Description;
			FStaticMeshAttributes Attributes(Description);
			Attributes.Register();
			const FPolygonGroupID Group = Description.CreatePolygonGroup();
			Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Base");
			for (int32 Corner = 0; Corner + 2 < Shape.Indices.Num(); Corner += 3)
			{
				const FVector3f P[3] = { Shape.Positions[Shape.Indices[Corner]], Shape.Positions[Shape.Indices[Corner + 1]], Shape.Positions[Shape.Indices[Corner + 2]] };
				const FVector3f Normal = FVector3f::CrossProduct(P[1] - P[0], P[2] - P[0]).GetSafeNormal();
				if (Normal.IsNearlyZero())
				{
					continue;
				}
				const FVector3f Tangent = FMath::Abs(Normal.Z) > 0.9f ? FVector3f(1, 0, 0) : FVector3f::CrossProduct(Normal, FVector3f(0, 0, 1)).GetSafeNormal();
				TArray<FVertexInstanceID> Instances;
				for (int32 Side = 0; Side < 3; ++Side)
				{
					const FVertexID Vertex = Description.CreateVertex();
					Attributes.GetVertexPositions()[Vertex] = P[Side];
					const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertex);
					Attributes.GetVertexInstanceNormals()[Instance] = Normal;
					Attributes.GetVertexInstanceTangents()[Instance] = Tangent;
					Attributes.GetVertexInstanceBinormalSigns()[Instance] = 1.0f;
					Attributes.GetVertexInstanceColors()[Instance] = FLinearColor::FromSRGBColor(Shape.Colors[Shape.Indices[Corner + Side]]);
					Attributes.GetVertexInstanceUVs().Set(Instance, 0, FVector2f::ZeroVector);
					Instances.Add(Instance);
				}
				(void)Description.CreatePolygon(Group, Instances);
			}
			if (Description.Polygons().Num() == 0)
			{
				return nullptr;
			}
			UStaticMesh* Mesh = NewObject<UStaticMesh>(&Outer);
			Mesh->bAllowCPUAccess = true; // so that this peer can send it on, as the host did
			Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, TEXT("Base")));
			UStaticMesh::FBuildMeshDescriptionsParams Params;
			Params.bMarkPackageDirty = false;
			Params.bFastBuild = true;
			Params.bAllowCpuAccess = true;
			return Mesh->BuildFromMeshDescriptions({ &Description }, Params) ? Mesh : nullptr;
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
					Entry.Meshes.Reset();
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
			UMaterialInterface* Material = nullptr;
			for (const FStructureData& Source : Entry.Data.Structures)
			{
				UDFSimStructureDef* Structure = NewObject<UDFSimStructureDef>(&Pack);
				Structure->Id = Source.Id;
				Structure->bRequiresOre = Source.bRequiresOre;
				Structure->Machine.Recipe = Source.Recipe == INDEX_NONE ? nullptr : Entry.Recipes[Source.Recipe].Get();
				Structure->Machine.InputSlots = Source.InputSlots;
				Structure->Machine.InputLimit = Source.InputLimit;
				Structure->Machine.OutputLimit = Source.OutputLimit;
				Structure->Machine.HandOnInterval = Source.HandOnInterval;
				Structure->DisplayName = FText::FromString(Source.Name);
				if (!Source.Mesh.Indices.IsEmpty())
				{
					// Art is not the game: a mesh that cannot be made leaves the structure as a block
					Material = Material != nullptr ? Material : LoadObject<UMaterialInterface>(nullptr, MeshMaterialPath);
					UStaticMesh* Mesh = MakeMesh(Pack, Source.Mesh, Material);
					if (Mesh != nullptr)
					{
						Entry.Meshes.Add(TStrongObjectPtr<UStaticMesh>(Mesh));
						Structure->Mesh = Mesh;
						Structure->Material = Material;
					}
					else
					{
						UE_LOG(LogDFSim, Warning, TEXT("The mesh of structure %d of the fetched mod %s could not be made: it is drawn as a block"), Source.Id, *PackIdToString(Pack.PackId));
					}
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
			Writer.WriteI32(Machine.Recipe != nullptr ? Recipes.IndexOfByKey(Machine.Recipe.Get()) : INDEX_NONE);
			Writer.WriteI32(Machine.InputSlots);
			Writer.WriteI32(Machine.InputLimit);
			Writer.WriteI32(Machine.OutputLimit);
			Writer.WriteI32(Machine.HandOnInterval);
			WriteText(Writer, Structure->DisplayName);

			// The art is not what the game needs, so a mesh that cannot be sent is left out and the structure is drawn as a block
			FMeshData Shape;
			FString Why;
			const UStaticMesh* Mesh = Structure->Mesh.IsNull() ? nullptr : Structure->Mesh.LoadSynchronous();
			const bool bShape = Mesh != nullptr && GetShape(*Mesh, Shape, Why);
			if (Mesh != nullptr && !bShape)
			{
				UE_LOG(LogDFSim, Warning, TEXT("%s: its mesh is not sent, %s"), *Structure->GetPathName(), *Why);
			}
			Writer.WriteU8(bShape ? 1 : 0);
			if (bShape)
			{
				WriteShape(Writer, Shape);
			}
		}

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
	}
} // namespace DFSimContent
