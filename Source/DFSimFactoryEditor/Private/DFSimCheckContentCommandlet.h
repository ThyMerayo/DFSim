// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "Commandlets/Commandlet.h"
#include "CoreMinimal.h"

#include "DFSimCheckContentCommandlet.generated.h"

// Checks every content asset of the project and its plugins the way saving it does: each asset's numbers, its id against the Registry.json of its folder, and each
// pack by compiling it. It lists what is wrong and exits with 1 if anything is, so a build can run it before a cook:
//
//   UnrealEditor-Cmd.exe <project> -run=DFSimCheckContent [-Path=/DFSim/Base]
//
// -Path limits the check to the assets under a path. An asset that is in no pack is checked too, which is how an asset whose id was retired and that was not
// deleted is found.
UCLASS()
class UDFSimCheckContentCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
