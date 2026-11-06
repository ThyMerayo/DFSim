// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "Commandlets/Commandlet.h"
#include "CoreMinimal.h"

#include "DFSimCreateSampleModCommandlet.generated.h"

// Makes the assets of the sample mod, under /DFSim/SampleMod (the folder Content/SampleMod): a content pack with a Steel item and a Foundry that casts it out of two of the
// base game's plates, which is how a mod uses another pack's items. It makes them the way an author does, with the tools of the content assets: the pack takes
// the pack id of the registry of its folder (a new random one the first time, when the Registry.json is made), and each item and structure takes the next id
// from that registry. It checks that the mod compiles with the base game:
//
//   UnrealEditor-Cmd.exe <project> -run=DFSimCreateSampleMod
//
// An asset that already exists is updated, not replaced, and the registry and its pack id stay as they are.
UCLASS()
class UDFSimCreateSampleModCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
