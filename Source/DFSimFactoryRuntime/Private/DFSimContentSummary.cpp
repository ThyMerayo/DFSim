// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimContentSummary.h"

#if WITH_EDITOR

#include "DFSimContentAssets.h"

namespace DFSimContent
{
	namespace
	{
		FString NameOf(const UDFSimItemDef* Item)
		{
			if (Item == nullptr)
			{
				return TEXT("(no item)");
			}
			return Item->DisplayName.IsEmpty() ? Item->GetName() : Item->DisplayName.ToString();
		}

		// What one stack holds at most: its limit, or the item's stack size when the limit is 0, and never more than that
		FString Capacity(const UDFSimItemDef* Item, int32 Limit)
		{
			if (Item == nullptr)
			{
				return Limit > 0 ? FString::FromInt(Limit) : FString(TEXT("the stack size of its item"));
			}
			return FString::FromInt(Limit > 0 ? FMath::Min(Limit, Item->StackSize) : Item->StackSize);
		}

		void AddLines(FString& InOut, const TCHAR* Side, const TArray<FDFSimRecipeLine>& Lines, int32 Limit)
		{
			for (int32 Index = 0; Index < Lines.Num(); ++Index)
			{
				InOut += FString::Printf(TEXT("%s stack %d: %s, %d a batch, holds up to %s\n"), Side, Index + 1, *NameOf(Lines[Index].Item), Lines[Index].Amount, *Capacity(Lines[Index].Item, Limit));
			}
		}

		FString Describe(const UDFSimRecipeDef* Recipe, int32 InputSlots, int32 InputLimit, int32 OutputLimit, int32 HandOnInterval)
		{
			FString Text;
			if (Recipe != nullptr)
			{
				AddLines(Text, TEXT("Input"), Recipe->Inputs, InputLimit);
				AddLines(Text, TEXT("Output"), Recipe->Outputs, OutputLimit);
				Text += FString::Printf(TEXT("A batch takes %d ticks.\n"), Recipe->Ticks);
			}
			else
			{
				Text += FString::Printf(TEXT("%d input stacks of any item, each holds up to %s.\nNo output stacks, no recipe.\n"), InputSlots, *Capacity(nullptr, InputLimit));
			}
			Text += HandOnInterval > 0 ? FString::Printf(TEXT("Hands an item on every %d ticks."), HandOnInterval) : FString(TEXT("Hands nothing on."));
			return Text;
		}
	} // namespace

	FString DescribeStacks(const UDFSimStructureDef& Structure)
	{
		const FDFSimMachine& Machine = Structure.Machine;
		return Describe(Machine.Recipe, Machine.InputSlots, Machine.InputLimit, Machine.OutputLimit, Machine.HandOnInterval);
	}

	FString DescribeStacks(const UDFSimRecipeDef& Recipe)
	{
		return Describe(&Recipe, 0, 0, 0, 0);
	}
} // namespace DFSimContent

#endif
