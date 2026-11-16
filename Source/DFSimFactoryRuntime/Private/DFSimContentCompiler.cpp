// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimContentCompiler.h"

#include "UObject/Package.h"

#include "DFSimContentAssets.h"
#include "DFSimLog.h"

namespace DFSimContent
{
	const TCHAR* const BasePackPath = TEXT("/DFSim/Base/DA_BasePack.DA_BasePack");

	namespace
	{
		FString Describe(const UObject& Asset)
		{
			return Asset.GetPathName();
		}

		FString CheckLines(const UDFSimRecipeDef& Recipe, const TArray<FDFSimRecipeLine>& Lines, const TCHAR* Side, int32 Least)
		{
			if (Lines.Num() < Least || Lines.Num() > DFSim::MaxRecipeItems)
			{
				return FString::Printf(TEXT("%s: a recipe has %d to %d %s lines, not %d"), *Describe(Recipe), Least, DFSim::MaxRecipeItems, Side, Lines.Num());
			}
			for (int32 Index = 0; Index < Lines.Num(); ++Index)
			{
				if (Lines[Index].Item == nullptr)
				{
					return FString::Printf(TEXT("%s: %s line %d has no item"), *Describe(Recipe), Side, Index);
				}
				if (Lines[Index].Amount < 1 || Lines[Index].Amount > 255)
				{
					return FString::Printf(TEXT("%s: the amount of %s line %d is %d, not 1 to 255"), *Describe(Recipe), Side, Index, Lines[Index].Amount);
				}
				for (int32 Other = 0; Other < Index; ++Other)
				{
					if (Lines[Other].Item == Lines[Index].Item)
					{
						return FString::Printf(TEXT("%s: %s lines %d and %d are the same item"), *Describe(Recipe), Side, Other, Index);
					}
				}
			}
			return FString();
		}

		const TCHAR* ErrorText(DFSim::EContentError Error)
		{
			switch (Error)
			{
				case DFSim::EContentError::NoKinds:
					return TEXT("the pack has no structures");
				case DFSim::EContentError::BadId:
					return TEXT("an id is zero");
				case DFSim::EContentError::IdsNotAscending:
					return TEXT("ids are not in ascending order");
				case DFSim::EContentError::BadItem:
					return TEXT("an item has a stack of no size");
				case DFSim::EContentError::BadReference:
					return TEXT("a machine or a recipe refers to a row that is not there");
				case DFSim::EContentError::NoMachine:
					return TEXT("a structure has no machine");
				case DFSim::EContentError::BadParameter:
					return TEXT("a machine's stacks do not fit its recipe or hold nothing");
				case DFSim::EContentError::BadRecipe:
					return TEXT("a recipe takes less than two ticks, makes nothing, or repeats an item");
				case DFSim::EContentError::TooManyPacks:
					return TEXT("there are more than 255 packs");
				case DFSim::EContentError::BadSize:
					return TEXT("a structure's box is smaller than a cell or larger than a chunk");
				case DFSim::EContentError::BadPort:
					return TEXT("a port is not on a face of the box, is repeated, or a kind has more than one output port");
				case DFSim::EContentError::BadSlope:
					return TEXT("a structure that hangs rises more than one level in two cells between its input and its output");
				case DFSim::EContentError::BadStacking:
					return TEXT("a structure that hangs is also a surface");
				default:
					return TEXT("unknown");
			}
		}
	} // namespace

	FString CheckItem(const UDFSimItemDef& Item)
	{
		if (Item.Id < 1 || Item.Id > 65535)
		{
			return FString::Printf(TEXT("%s: the id is %d, not 1 to 65535"), *Describe(Item), Item.Id);
		}
		if (Item.StackSize < 1 || Item.StackSize > 65535)
		{
			return FString::Printf(TEXT("%s: the stack size is %d, not 1 to 65535"), *Describe(Item), Item.StackSize);
		}
		return FString();
	}

	FString CheckRecipe(const UDFSimRecipeDef& Recipe)
	{
		if (Recipe.Ticks < 2 || Recipe.Ticks > 255)
		{
			return FString::Printf(TEXT("%s: a batch takes %d ticks, not 2 to 255"), *Describe(Recipe), Recipe.Ticks);
		}
		FString Error = CheckLines(Recipe, Recipe.Inputs, TEXT("input"), 0);
		return Error.IsEmpty() ? CheckLines(Recipe, Recipe.Outputs, TEXT("output"), 1) : Error;
	}

	FString CheckStructure(const UDFSimStructureDef& Structure)
	{
		if (Structure.Id < 1 || Structure.Id > 65535)
		{
			return FString::Printf(TEXT("%s: the id is %d, not 1 to 65535"), *Describe(Structure), Structure.Id);
		}
		if (Structure.Width < 1 || Structure.Width > DFSim::CellsPerChunk || Structure.Depth < 1 || Structure.Depth > DFSim::CellsPerChunk || Structure.Height < 1
			|| Structure.Height > DFSim::MaxBoxHeight)
		{
			return FString::Printf(TEXT("%s: the box is %d x %d x %d cells, not 1 to %d wide and deep and 1 to %d tall"), *Describe(Structure), Structure.Width, Structure.Depth,
				Structure.Height, DFSim::CellsPerChunk, DFSim::MaxBoxHeight);
		}
		if (Structure.Ports.Num() > DFSim::MaxPorts)
		{
			return FString::Printf(TEXT("%s: it has %d ports, at most %d"), *Describe(Structure), Structure.Ports.Num(), DFSim::MaxPorts);
		}
		for (const FDFSimPort& Port : Structure.Ports)
		{
			if (Port.X < 0 || Port.X > 255 || Port.Y < 0 || Port.Y > 255 || Port.Level < 0 || Port.Level > 255)
			{
				return FString::Printf(TEXT("%s: a port is outside the box"), *Describe(Structure));
			}
		}
		const FDFSimMachine& Machine = Structure.Machine;
		if (Machine.InputSlots < 0 || Machine.InputSlots > 255 || Machine.InputLimit < 0 || Machine.InputLimit > 255 || Machine.OutputLimit < 0 || Machine.OutputLimit > 255
			|| Machine.HandOnInterval < 0 || Machine.HandOnInterval > 255)
		{
			return FString::Printf(TEXT("%s: a machine number is outside 0 to 255"), *Describe(Structure));
		}
		return Machine.Recipe != nullptr ? CheckRecipe(*Machine.Recipe) : FString();
	}

	bool Compile(const UDFSimContentPack& Pack, DFSim::FContent& OutContent, FString& OutError)
	{
		const UDFSimContentPack* Packs[] = { &Pack };
		return Compile(Packs, OutContent, OutError);
	}

	bool Compile(TConstArrayView<const UDFSimContentPack*> Packs, DFSim::FContent& OutContent, FString& OutError)
	{
		using namespace DFSim;

		OutContent = FContent();
		OutError.Reset();
		const auto Fail = [&](const FString& Reason) {
			OutContent = FContent();
			OutError = Reason;
			return false;
		};

		for (int32 Index = 0; Index < Packs.Num(); ++Index)
		{
			if (Packs[Index] == nullptr)
			{
				return Fail(TEXT("a pack of the set is empty"));
			}
			for (int32 Other = 0; Other < Index; ++Other)
			{
				if (Packs[Other]->PackId == Packs[Index]->PackId)
				{
					return Fail(FString::Printf(TEXT("%s and %s have the same pack id, %016llx"), *Describe(*Packs[Other]), *Describe(*Packs[Index]), Packs[Index]->PackId));
				}
			}
		}

		// The items, in the order of their ids
		struct FItemSource
		{
			PackId Pack;
			const UDFSimItemDef* Item;
		};
		TArray<FItemSource> Items;
		for (const UDFSimContentPack* Pack : Packs)
		{
			for (const TObjectPtr<UDFSimItemDef>& Item : Pack->Items)
			{
				if (Item == nullptr)
				{
					return Fail(FString::Printf(TEXT("%s: an item of the pack is empty"), *Describe(*Pack)));
				}
				const FString Error = CheckItem(*Item);
				if (!Error.IsEmpty())
				{
					return Fail(Error);
				}
				Items.Add({ Pack->PackId, Item });
			}
		}
		Items.Sort([](const FItemSource& A, const FItemSource& B) { return A.Pack != B.Pack ? A.Pack < B.Pack : A.Item->Id < B.Item->Id; });
		TMap<const UDFSimItemDef*, int32> ItemIndices;
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			if (Index > 0 && Items[Index - 1].Pack == Items[Index].Pack && Items[Index - 1].Item->Id == Items[Index].Item->Id)
			{
				return Fail(FString::Printf(TEXT("%s and %s have the same id, %d"), *Describe(*Items[Index - 1].Item), *Describe(*Items[Index].Item), Items[Index].Item->Id));
			}
			FItemDef Def;
			Def.Pack = Items[Index].Pack;
			Def.Id = static_cast<ItemId>(Items[Index].Item->Id);
			Def.StackSize = static_cast<ItemCount>(Items[Index].Item->StackSize);
			ItemIndices.Add(Items[Index].Item, OutContent.AddItem(Def));
		}

		// The kinds, in the order of their ids
		struct FStructureSource
		{
			PackId Pack;
			const UDFSimStructureDef* Structure;
		};
		TArray<FStructureSource> Structures;
		for (const UDFSimContentPack* Pack : Packs)
		{
			for (const TObjectPtr<UDFSimStructureDef>& Structure : Pack->Structures)
			{
				if (Structure == nullptr)
				{
					return Fail(FString::Printf(TEXT("%s: a structure of the pack is empty"), *Describe(*Pack)));
				}
				const FString Error = CheckStructure(*Structure);
				if (!Error.IsEmpty())
				{
					return Fail(Error);
				}
				Structures.Add({ Pack->PackId, Structure });
			}
		}
		Structures.Sort([](const FStructureSource& A, const FStructureSource& B) { return A.Pack != B.Pack ? A.Pack < B.Pack : A.Structure->Id < B.Structure->Id; });

		const auto LinesOf = [&](const UDFSimRecipeDef& Recipe, const TArray<FDFSimRecipeLine>& Lines, FRecipeItem* Out, FString& OutReason) {
			for (int32 Line = 0; Line < Lines.Num(); ++Line)
			{
				const int32* Index = ItemIndices.Find(Lines[Line].Item);
				if (Index == nullptr)
				{
					OutReason = FString::Printf(TEXT("%s: %s is not in a pack of the set"), *Describe(Recipe), *Describe(*Lines[Line].Item));
					return false;
				}
				Out[Line].Item = static_cast<ItemIndex>(*Index);
				Out[Line].Amount = static_cast<uint8>(Lines[Line].Amount);
			}
			return true;
		};

		TMap<const UDFSimRecipeDef*, int32> RecipeRows;
		for (int32 Index = 0; Index < Structures.Num(); ++Index)
		{
			const UDFSimStructureDef& Structure = *Structures[Index].Structure;
			if (Index > 0 && Structures[Index - 1].Pack == Structures[Index].Pack && Structures[Index - 1].Structure->Id == Structure.Id)
			{
				return Fail(FString::Printf(TEXT("%s and %s have the same id, %d"), *Describe(*Structures[Index - 1].Structure), *Describe(Structure), Structure.Id));
			}

			const FDFSimMachine& Source = Structure.Machine;
			FMachineParams Machine;
			Machine.InputLimit = static_cast<uint8>(Source.InputLimit);
			Machine.OutputLimit = static_cast<uint8>(Source.OutputLimit);
			Machine.HandOnInterval = static_cast<uint8>(Source.HandOnInterval);
			if (Source.Recipe != nullptr)
			{
				const UDFSimRecipeDef& Recipe = *Source.Recipe;
				const int32* Row = RecipeRows.Find(&Recipe);
				if (Row == nullptr)
				{
					FRecipe Made;
					Made.Ticks = static_cast<uint8>(Recipe.Ticks);
					Made.NumInputs = static_cast<uint8>(Recipe.Inputs.Num());
					Made.NumOutputs = static_cast<uint8>(Recipe.Outputs.Num());
					FString Reason;
					if (!LinesOf(Recipe, Recipe.Inputs, Made.Inputs, Reason) || !LinesOf(Recipe, Recipe.Outputs, Made.Outputs, Reason))
					{
						return Fail(Reason);
					}
					Row = &RecipeRows.Add(&Recipe, OutContent.AddRecipe(Made));
				}
				Machine.Recipe = static_cast<ParamRow>(*Row);
				Machine.InputSlots = static_cast<uint8>(Recipe.Inputs.Num());
				Machine.OutputSlots = static_cast<uint8>(Recipe.Outputs.Num());
			}
			else
			{
				Machine.InputSlots = static_cast<uint8>(Source.InputSlots);
			}

			FStructureDef Def;
			Def.Pack = Structures[Index].Pack;
			Def.Id = static_cast<KindId>(Structure.Id);
			Def.bRequiresOre = Structure.bRequiresOre;
			Def.Width = static_cast<uint8>(Structure.Width);
			Def.Depth = static_cast<uint8>(Structure.Depth);
			Def.Height = static_cast<uint8>(Structure.Height);
			Def.bSurface = Structure.bSurface;
			Def.bHanging = Structure.bHanging;
			Def.NumPorts = static_cast<uint8>(Structure.Ports.Num());
			for (int32 Port = 0; Port < Structure.Ports.Num(); ++Port)
			{
				const FDFSimPort& PortSource = Structure.Ports[Port];
				FPortDef& Made = Def.Ports[Port];
				Made.X = static_cast<uint8>(PortSource.X);
				Made.Y = static_cast<uint8>(PortSource.Y);
				Made.Level = static_cast<uint8>(PortSource.Level);
				Made.Direction = static_cast<uint8>(PortSource.Direction);
				Made.bOutput = PortSource.bOutput;
			}
			Def.Machine = static_cast<ParamRow>(OutContent.AddMachine(Machine));
			(void)OutContent.AddKind(Def);
		}

		const EContentError Error = OutContent.Validate();
		if (Error != EContentError::None)
		{
			return Fail(FString::Printf(TEXT("%s: %s"), Packs.Num() == 1 ? *Describe(*Packs[0]) : TEXT("the packs"), ErrorText(Error)));
		}
		return true;
	}

	const DFSim::FContent& GetBaseContent()
	{
		static const DFSim::FContent Content = []() {
			DFSim::FContent Compiled;
			FString Error;
			const UDFSimContentPack* Pack = LoadObject<UDFSimContentPack>(nullptr, BasePackPath);
			if (Pack == nullptr)
			{
				Error = FString::Printf(TEXT("the pack %s could not be loaded"), BasePackPath);
			}
			else if (Compile(*Pack, Compiled, Error))
			{
				UE_LOG(LogDFSim, Log, TEXT("Content: the base game, %d structures and %d items, hash %016llx"), Compiled.Num(), Compiled.NumItems(), Compiled.Hash());
				return Compiled;
			}
			UE_LOG(LogDFSim, Error, TEXT("Content: the base game's assets are unusable (%s); the built-in base content is used"), *Error);
			return DFSim::FContent::MakeBase();
		}();
		return Content;
	}
} // namespace DFSimContent
