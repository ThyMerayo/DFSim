// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DFSimFactoryScene.h"

#include "DFSimFactoryView.generated.h"

class UCameraComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UDFSimSubsystem;

// Draws the factory of the world's running session from above, with the engine's basic cubes: one instanced mesh per
// layer of DFSimView::FFactoryScene, rebuilt whenever the simulation has run a tick. It only reads the simulation, so
// what it shows can never change what is simulated. Place one in the level, or spawn it; it makes itself the local
// player's view.
UCLASS()
class DFSIMRUNTIME_API ADFSimFactoryView : public AActor
{
	GENERATED_BODY()

public:
	ADFSimFactoryView();

	// Side of a tile, in world units
	UPROPERTY(EditAnywhere, Category = "DFSim")
	float TileSize = 100.0f;

	virtual void Tick(float DeltaSeconds) override;

private:
	void SetUp();

	// Frames the grid in the window as it is now
	void Fit();

	// The factory simulation of the running session, or null while there is none or it is another game
	const DFSim::FFactorySimulation* FindFactory() const;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> LayerMeshes;

	bool bSetUp = false;
	bool bViewSet = false;
	bool bDrawn = false;
	uint32 DrawnTick = 0;
	uint64 DrawnHash = 0;
};
