// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DFSimFactoryScene.h"

#include "DFSimFactoryView.generated.h"

class UCameraComponent;
class UCanvas;
class UDFSimContentPack;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UDFSimSubsystem;

// Draws the factory of the world's running session from above: one instanced mesh for the ground, the ore and the arrows, one for each kind of structure and one
// for each kind of item of the session's content, rebuilt whenever the simulation has run a tick. A kind is drawn with the mesh and the material of its structure
// asset in the base pack (matched by id), and as a colored block of the engine's basic cube when the asset has none. It only reads the simulation, so what it
// shows can never change what is simulated. Place one in the level, or spawn it; it makes itself the local player's view.
//
// It is also where the local player builds: the mouse picks a tile, the left button places the selected structure (1 to 9 pick the first nine kinds, which are
// belt, miner, furnace, chest and assembler in the base game; R turns it), the right button takes down what stands there. Each click is only queued as a command
// for the session, so it happens on every peer at the same tick, or not at all.
UCLASS()
class DFSIMFACTORYRUNTIME_API ADFSimFactoryView : public AActor
{
	GENERATED_BODY()

public:
	ADFSimFactoryView();

	// Side of a tile, in world units
	UPROPERTY(EditAnywhere, Category = "DFSim")
	float TileSize = 100.0f;

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// Puts the cursor on a tile as if the mouse were there, until the mouse moves over the grid: for the smoke runs, which have no mouse
	void HoverAt(int32 X, int32 Y);

private:
	void SetUp(const DFSim::FFactorySimulation& Factory);

	// Frames the grid in the window as it is now
	void Fit();

	// Reads the mouse and keys of the local player and queues what they ask for
	void HandleInput(APlayerController& Controller);

	// Shows the selection on the screen
	void ShowHelp() const;

	// Shows who the local player is, how far the game has got and whether the peers still agree
	void ShowStatus(const DFSim::FFactorySimulation& Factory) const;

	// The factory simulation of the running session, or null while there is none or it is another game
	const DFSim::FFactorySimulation* FindFactory() const;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> Camera;

	// The ground, the ore and the arrows, by DFSimView::ELayer
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> LayerMeshes;

	// One for each kind of structure and each kind of item, by runtime index (entry 0 is empty)
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> KindMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> ItemMeshes;

	// Keeps the assets of the packs loaded: the base game's and those of the mods the kinds come from
	UPROPERTY(Transient)
	TArray<TObjectPtr<UDFSimContentPack>> Packs;

	// How each kind is drawn and what it is called, by runtime index
	TArray<DFSimView::FKindLook> Looks;
	TArray<FString> KindNames;

	// The marks that show who built what, one mesh per player color
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> OwnerMeshes;

	// Draws the cursor on the screen's canvas, after the scene is done: the temporal anti-aliasing smears whatever jumps between frames (the
	// instanced cubes have no motion vectors), and a cursor that follows the mouse leaves a ghost behind
	void DrawCursor(UCanvas* Canvas, APlayerController* Controller);

	FDelegateHandle CursorDrawHandle;
	bool bHover = false;
	bool bHoverForced = false;
	int32 HoverX = 0;
	int32 HoverY = 0;

	// The runtime index of the kind the player builds
	DFSim::KindIndex Selected = 1;
	DFSim::EDirection Heading = DFSim::EDirection::East;

	bool bSetUp = false;
	bool bDrawn = false;
	bool bHelpShown = false;
	uint32 DrawnTick = 0;
	uint64 DrawnHash = 0;
};
