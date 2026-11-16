// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DFSimFactoryScene.h"
#include "DFSimPendingPlacements.h"

#include "DFSimFactoryView.generated.h"

class UCameraComponent;
class UCanvas;
class UDFSimContentPack;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UDFSimSubsystem;

// Draws the factory of the world's running session as a player standing in it (first person; Tab looks down on it from above instead): one instanced mesh for the ground, the ore and the arrows, one
// for each kind of structure and one for each kind of item of the session's content, rebuilt whenever the simulation has run a tick. A kind is drawn with the mesh and the material of its structure
// asset in the base pack (matched by id), and as a colored block of the engine's basic cube when the asset has none. It only reads the simulation, so what it
// shows can never change what is simulated. Place one in the level, or spawn it; it makes itself the local player's view.
//
// It is also where the local player builds: the crosshair (from above, the mouse) picks a tile and the selected structure is shown there as a ghost, green where
// the simulation would let it be built and red where it would refuse; the left button places it (1 to 9 pick the first nine kinds, which are belt, miner,
// furnace, chest and assembler in the base game; R turns it), the right button takes down what stands there. W, A, S and D walk and the mouse looks around. Each
// click is only queued as a command for the session, so it happens on every peer at the same tick, or not at all. Where the player stands and looks is local and
// nowhere in the simulation.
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

	// Frames the grid in the window as it is now (from above)
	void Fit();

	// Looking down on the whole grid, or standing in it: the camera, the mouse and what the cursor is drawn as follow
	enum class EViewMode : uint8
	{
		FirstPerson,
		TopDown
	};
	void ApplyMode(APlayerController& Controller);

	// Turns the view with the mouse and walks with the keys, then puts the camera at the eye
	void Walk(APlayerController& Controller, float DeltaSeconds);

	// Shows the selected structure on the aimed tile, green or red by what the simulation would say to placing it there
	void ShowGhost(const DFSim::FFactorySimulation& Factory);

	// Shows each placement the local player sent that has not run yet, where it was clicked, in a tint of its own, until the simulation has run it (see
	// DFSimView::FPendingPlacements)
	void ShowPending(const DFSim::FFactorySimulation& Factory);

	// Reads the mouse and keys of the local player and queues what they ask for
	void HandleInput(APlayerController& Controller, float DeltaSeconds);

	// Shows the selection on the screen
	void ShowHelp() const;

	// Shows who the local player is, how far the game has got and whether the peers still agree
	void ShowStatus(const DFSim::FFactorySimulation& Factory) const;

	// Measures what the player feels of the lockstep: the frames and the ticks of the simulation a second, and how long a placement takes from the click to the
	// structure standing in this window
	void Measure(const DFSim::FFactorySimulation& Factory, float DeltaSeconds);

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

	// The ghost: one mesh swapped for the selected kind's, with a material that shows whether it can be built
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Ghost;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GhostCan;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GhostCannot;

	// The ghosts of the placements on their way: a mesh for each, made when there are that many, and a tint that says it is on its way
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GhostPending;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PendingGhosts;

	DFSimView::FPendingPlacements Pending;

	// The marks that show who built what, one mesh per player color
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> OwnerMeshes;

	// Draws the cursor on the screen's canvas, after the scene is done: the temporal anti-aliasing smears whatever jumps between frames (the
	// instanced cubes have no motion vectors), and a cursor that follows the mouse leaves a ghost behind
	void DrawCursor(UCanvas* Canvas, APlayerController* Controller);

	FDelegateHandle CursorDrawHandle;
	EViewMode Mode = EViewMode::FirstPerson;
	bool bModeApplied = false;

	// Where the player's eye is, and where it looks: the way it faces in degrees (0 along +X) and how far up. They are local to this peer
	FVector Eye = FVector::ZeroVector;
	float Yaw = 0.0f;
	float Pitch = -25.0f;

	bool bHover = false;
	bool bHoverForced = false;
	int32 HoverX = 0;
	int32 HoverY = 0;
	// The cursor is over the top of a structure with a surface, which a structure built now stands on: at this level
	bool bHoverOnSurface = false;
	int32 HoverSurfaceLevel = 0;

	// The runtime index of the kind the player builds
	DFSim::KindIndex Selected = 1;
	DFSim::EDirection Heading = DFSim::EDirection::East;

	bool bSetUp = false;
	bool bDrawn = false;
	bool bHelpShown = false;

	// What Measure found: the frames and the simulation's ticks a second, and the last placement's time from click to built in milliseconds (-1 for none yet)
	float Fps = 0.0f;
	float TicksPerSecond = 0.0f;
	float LastBuildMs = -1.0f;
	double RateSince = 0.0;
	uint32 RateTick = 0;
	double ClickAt = 0.0;
	int32 ClickX = 0;
	int32 ClickY = 0;
	int32 ClickLevel = 0;
	uint32 ClickKind = 0;
	bool bClickPending = false;
	uint32 DrawnTick = 0;
	uint64 DrawnHash = 0;
};
