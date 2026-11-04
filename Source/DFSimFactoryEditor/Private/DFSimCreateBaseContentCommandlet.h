// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "Commandlets/Commandlet.h"
#include "CoreMinimal.h"

#include "DFSimCreateBaseContentCommandlet.generated.h"

// Makes the Data Assets and the registry of the base game from the built-in base content (DFSim::FContent::MakeBase), under /DFSim/Base. It is how the base assets
// were first made, and it checks that what it made compiles back to the same table:
//
//   UnrealEditor-Cmd.exe <project> -run=DFSimCreateBaseContent
//
// An asset that already exists is updated, not replaced.
UCLASS()
class UDFSimCreateBaseContentCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
