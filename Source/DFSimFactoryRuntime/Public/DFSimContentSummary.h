// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR

class UDFSimRecipeDef;
class UDFSimStructureDef;

// What the designer cannot see in the asset: the stacks a machine ends up with. They are not set anywhere, they come from the recipe (an input stack for each
// input line, an output stack for each output line) or, with no recipe, from the number of input slots, and each holds up to its limit or the stack size of
// its item, whichever is less. The details panels of the structure and the recipe show these (DFSimFactoryEditor), and the text is made here so that it is
// tested with the rest.
namespace DFSimContent
{
	// The stacks of a structure's machine, one line for each stack and one for the timing
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FString DescribeStacks(const UDFSimStructureDef& Structure);

	// The stacks a machine that works the recipe has, with no limit set on them (the structure sets those)
	[[nodiscard]] DFSIMFACTORYRUNTIME_API FString DescribeStacks(const UDFSimRecipeDef& Recipe);
} // namespace DFSimContent

#endif
