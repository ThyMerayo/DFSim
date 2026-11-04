// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DFSimFactoryScene.h"

#include "DFSimFactoryView.generated.h"

class UCameraComponent;
class UCanvas;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UDFSimSubsystem;

// Draws the factory of the world's running session from above, with the engine's basic cubes: one instanced mesh per
// layer of DFSimView::FFactoryScene, rebuilt whenever the simulation has run a tick. It only reads the simulation, so
// what it shows can never change what is simulated. Place one in the level, or spawn it; it makes itself the local
// player's view.
//
// It is also where the local player builds: the mouse picks a tile, the left button places the selected building (1 to
// 5 pick belt, miner, furnace, chest or assembler, R turns it), the right button takes down what stands there. Each click is only
// queued as a command for the session, so it happens on every peer at the same tick, or not at all.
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
	void SetUp();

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

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> LayerMeshes;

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

	DFSim::EBuilding Selected = DFSim::EBuilding::Belt;
	DFSim::EDirection Heading = DFSim::EDirection::East;

	bool bSetUp = false;
	bool bDrawn = false;
	bool bHelpShown = false;
	uint32 DrawnTick = 0;
	uint64 DrawnHash = 0;
};
