// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "DFSimContentAssets.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UTexture2D;

// The Data Assets a designer or a modder authors the factory's content with. The simulation never sees them: DFSimContent::Compile turns the assets of a pack
// into the immutable table the simulation reads (DFSim::FContent), and everything that can change what is simulated is in the Simulation category; the art is
// not read by the simulation and not hashed. None of these can be subclassed in Blueprint, so a mod is data and carries no logic.
//
// Cooking checks every asset the way saving does (see PreSave): what is wrong is logged as an error, so a build with a pack that disagrees with its registry shows
// it, and the editor can check a project's packs at any time with the DFSimCheckContent commandlet.
//
// The id of an item or of a structure is permanent, never reused and never renumbered. It is given by the registry of the pack (a Registry.json next to its
// assets, name to id): the name is the name of the asset (DA_<name>, as for every Data Asset), and the validation of an asset refuses an id that is not the registry's.

// One kind of item
UCLASS(NotBlueprintable)
class DFSIMFACTORYRUNTIME_API UDFSimItemDef : public UDataAsset
{
	GENERATED_BODY()

public:
	// The permanent id, from the registry (1 to 65535)
	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "1", ClampMax = "65535"))
	int32 Id = 0;

	// The most of this item one stack of a machine holds
	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "1", ClampMax = "65535"))
	int32 StackSize = 100;

	UPROPERTY(EditAnywhere, Category = "Art")
	FText DisplayName;

	UPROPERTY(EditAnywhere, Category = "Art")
	TSoftObjectPtr<UTexture2D> Icon;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;

	virtual void PreSave(FObjectPreSaveContext SaveContext) override;

	// A copy made in the content browser is a new item (structure): it takes the id the registry gives its name, not the original's
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;

	// Gives the asset its place in the registry of its folder (see FDFSimRegistry): if its name has an entry the asset takes that id, and if not the name gets the
	// next id nobody has had, which is written to Registry.json. False, with the reason, when it cannot (the asset is not saved in a folder with a registry)
	bool AssignId(FString& OutError);

	// Gives up the asset's id: its name leaves the registry and the id goes on the retired list for good, and the asset has no id until it is given another. The
	// asset is not deleted, but it is not valid with an id the registry has retired, so it should be
	bool ReleaseId(FString& OutError);

	// The two above as buttons of the details panel
	UFUNCTION(CallInEditor, Category = "Registry")
	void GiveId();

	UFUNCTION(CallInEditor, Category = "Registry")
	void RetireId();
#endif
};

// A line of a recipe: an amount of one item
USTRUCT()
struct DFSIMFACTORYRUNTIME_API FDFSimRecipeLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Simulation")
	TObjectPtr<UDFSimItemDef> Item;

	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "1", ClampMax = "255"))
	int32 Amount = 1;
};

// What a machine turns into what: a batch takes the inputs out of the machine and, Ticks ticks later, puts the outputs into it. A recipe with no inputs makes its
// outputs out of nothing, as a miner does. A recipe has no id: a structure refers to it by the asset.
UCLASS(NotBlueprintable)
class DFSIMFACTORYRUNTIME_API UDFSimRecipeDef : public UDataAsset
{
	GENERATED_BODY()

public:
	// Ticks a batch takes (2 to 255)
	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "2", ClampMax = "255"))
	int32 Ticks = 2;

	// Up to four lines, all of different items
	UPROPERTY(EditAnywhere, Category = "Simulation")
	TArray<FDFSimRecipeLine> Inputs;

	// One to four lines, all of different items
	UPROPERTY(EditAnywhere, Category = "Simulation")
	TArray<FDFSimRecipeLine> Outputs;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
	virtual void PreSave(FObjectPreSaveContext SaveContext) override;
#endif
};

// What a structure does: it takes items in, may work a recipe on them, and hands items on to the structure it faces. With a recipe, the stacks of the machine
// are the lines of the recipe (an input stack for each input line, an output stack for each output line); without one, it has the input stacks given here and
// no output.
USTRUCT()
struct DFSIMFACTORYRUNTIME_API FDFSimMachine
{
	GENERATED_BODY()

	// The recipe it works, or none
	UPROPERTY(EditAnywhere, Category = "Simulation")
	TObjectPtr<UDFSimRecipeDef> Recipe;

	// How many input stacks it has when it works no recipe (a belt has one, a chest eight); with a recipe they are the recipe's input lines
	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "0", ClampMax = "255", EditCondition = "Recipe == nullptr"))
	int32 InputSlots = 1;

	// The most one input stack holds, 0 for the stack size of its item
	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "0", ClampMax = "255"))
	int32 InputLimit = 0;

	// The most one output stack holds, 0 for the stack size of its item
	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "0", ClampMax = "255"))
	int32 OutputLimit = 0;

	// Ticks between two items handed on to the structure it faces, 0 for none handed on
	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "0", ClampMax = "255"))
	int32 HandOnInterval = 0;
};

// The way a port faces out of the box of a structure facing east: the four horizontal directions (as for facing) and up and down
UENUM()
enum class EDFSimPortDirection : uint8
{
	East,
	North,
	West,
	South,
	Up,
	Down
};

// A place where a structure hands items on or takes them in, on a face of its box. It is given for a structure facing east, as a cell of the box counted from the
// lowest column, row and level, and the face it is on; the validation of the pack refuses one that is not on that face of the box.
USTRUCT()
struct DFSIMFACTORYRUNTIME_API FDFSimPort
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "0", ClampMax = "31"))
	int32 X = 0;

	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "0", ClampMax = "31"))
	int32 Y = 0;

	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "0", ClampMax = "31"))
	int32 Level = 0;

	UPROPERTY(EditAnywhere, Category = "Simulation")
	EDFSimPortDirection Direction = EDFSimPortDirection::East;

	// Hands items on (at most one port of a structure does) rather than taking them in
	UPROPERTY(EditAnywhere, Category = "Simulation")
	bool bOutput = false;
};

// One kind of structure
UCLASS(NotBlueprintable)
class DFSIMFACTORYRUNTIME_API UDFSimStructureDef : public UDataAsset
{
	GENERATED_BODY()

public:
	// The permanent id, from the registry (1 to 65535)
	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "1", ClampMax = "65535"))
	int32 Id = 0;

	// Whether it can only be placed where there is ore
	UPROPERTY(EditAnywhere, Category = "Simulation")
	bool bRequiresOre = false;

	// The box it fills, in cells, facing east: a quarter turn swaps the width and the depth. At most a chunk (16) wide and deep and 32 tall.
	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "1", ClampMax = "16"))
	int32 Width = 1;

	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "1", ClampMax = "16"))
	int32 Depth = 1;

	UPROPERTY(EditAnywhere, Category = "Simulation", meta = (ClampMin = "1", ClampMax = "32"))
	int32 Height = 1;

	// Whether the top of its box is a surface that other structures stand on (a floor, a platform): a structure built a level above the ground goes on the surface of
	// the one whose top is at that level under all of its footprint. Without it, nothing can be built on it.
	UPROPERTY(EditAnywhere, Category = "Simulation")
	bool bSurface = false;

	// Whether it may be held by its links where nothing stands under it: a conduit (a belt, an incline) is supported while a chain of links leads from it to a structure
	// that stands. An incline is one with an input port at one level and its output at another, rising at most one level in two cells, and it is not a surface.
	UPROPERTY(EditAnywhere, Category = "Simulation")
	bool bHanging = false;

	// Its ports, at most eight, at most one that hands on. With no input port it takes items from any side; with no output port it hands on to the cell past the
	// front of its box.
	UPROPERTY(EditAnywhere, Category = "Simulation")
	TArray<FDFSimPort> Ports;

	UPROPERTY(EditAnywhere, Category = "Simulation")
	FDFSimMachine Machine;

	UPROPERTY(EditAnywhere, Category = "Art")
	FText DisplayName;

	UPROPERTY(EditAnywhere, Category = "Art")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditAnywhere, Category = "Art")
	TSoftObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, Category = "Art")
	TSoftObjectPtr<UMaterialInterface> Material;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;

	virtual void PreSave(FObjectPreSaveContext SaveContext) override;

	// A copy made in the content browser is a new item (structure): it takes the id the registry gives its name, not the original's
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;

	// Gives the asset its place in the registry of its folder (see FDFSimRegistry): if its name has an entry the asset takes that id, and if not the name gets the
	// next id nobody has had, which is written to Registry.json. False, with the reason, when it cannot (the asset is not saved in a folder with a registry)
	bool AssignId(FString& OutError);

	// Gives up the asset's id: its name leaves the registry and the id goes on the retired list for good, and the asset has no id until it is given another. The
	// asset is not deleted, but it is not valid with an id the registry has retired, so it should be
	bool ReleaseId(FString& OutError);

	// The two above as buttons of the details panel
	UFUNCTION(CallInEditor, Category = "Registry")
	void GiveId();

	UFUNCTION(CallInEditor, Category = "Registry")
	void RetireId();
#endif
};

// A set of content: the base game, or a mod. Listing is explicit, not a scan, so the set and its order are the same for every peer. The recipes are the ones the
// structures refer to, and every item a recipe refers to must be in the pack.
UCLASS(NotBlueprintable)
class DFSIMFACTORYRUNTIME_API UDFSimContentPack : public UDataAsset
{
	GENERATED_BODY()

public:
	// The asset registry tag that holds the pack id (16 hex digits), so that a pack is found by its pack id without loading every pack (see DFSimContentSession.h)
	static const FName PackIdTag;

	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;

	// The id of the pack, from the Registry.json of its folder: 0 for the base game, and for a mod a random 64-bit number made when its registry was. It is
	// what the ids of the pack's items and kinds are under, so two mods never clash.
	UPROPERTY(VisibleAnywhere, Category = "Content")
	uint64 PackId = 0;

	UPROPERTY(EditAnywhere, Category = "Content")
	TArray<TObjectPtr<UDFSimItemDef>> Items;

	UPROPERTY(EditAnywhere, Category = "Content")
	TArray<TObjectPtr<UDFSimStructureDef>> Structures;

#if WITH_EDITOR
	// Compiling the pack is its validation: whatever the compiler refuses is reported here
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
	virtual void PreSave(FObjectPreSaveContext SaveContext) override;

	// Takes the pack id of the registry of its folder (see FDFSimRegistry). If the folder and the ones above it have no registry, one is made in the pack's own
	// folder, with a new random pack id: that is how a mod gets its pack id. False, with the reason, when it cannot (the asset is not saved anywhere)
	bool AssignPackId(FString& OutError);

	// The same as a button of the details panel
	UFUNCTION(CallInEditor, Category = "Registry")
	void GivePackId();
#endif
};
