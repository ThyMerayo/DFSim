// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimFactoryView.h"

#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "DFSimSubsystem.h"

namespace
{
	// The color of each layer, in DFSimView::ELayer order
	const FLinearColor LayerColors[static_cast<int32>(DFSimView::ELayer::Count)] = {
		FLinearColor(0.04f, 0.05f, 0.05f), // ground
		FLinearColor(0.35f, 0.15f, 0.04f), // ore
		FLinearColor(0.18f, 0.2f, 0.25f), // belt
		FLinearColor(0.9f, 0.9f, 0.3f), // arrow
		FLinearColor(0.7f, 0.25f, 0.05f), // miner
		FLinearColor(0.8f, 0.08f, 0.04f), // furnace
		FLinearColor(0.1f, 0.4f, 0.7f), // chest
		FLinearColor(0.8f, 0.4f, 0.1f), // ore item
		FLinearColor(0.7f, 0.75f, 0.8f), // plate item
	};
} // namespace

ADFSimFactoryView::ADFSimFactoryView()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->SetProjectionMode(ECameraProjectionMode::Orthographic);
	Camera->bConstrainAspectRatio = false;

	// A dark level would have the eye adaptation turn the colors to white: hold the exposure steady
	Camera->PostProcessBlendWeight = 1.0f;
	Camera->PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
	Camera->PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
	Camera->PostProcessSettings.AutoExposureMinBrightness = 1.0f;
	Camera->PostProcessSettings.AutoExposureMaxBrightness = 1.0f;
}

void ADFSimFactoryView::SetUp()
{
	bSetUp = true;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	for (int32 Index = 0; Index < static_cast<int32>(DFSimView::ELayer::Count); ++Index)
	{
		UInstancedStaticMeshComponent* Layer = NewObject<UInstancedStaticMeshComponent>(this);
		Layer->SetStaticMesh(Cube);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetCastShadow(false);
		Layer->SetupAttachment(GetRootComponent());
		if (Base != nullptr)
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
			Material->SetVectorParameterValue(TEXT("Color"), LayerColors[Index]);
			Layer->SetMaterial(0, Material);
		}
		Layer->RegisterComponent();
		LayerMeshes.Add(Layer);
	}

	// The levels a game starts on may have no light at all: a key light and a weaker one from the other side
	const float Intensities[2] = { 2.5f, 1.0f };
	const FRotator Directions[2] = { FRotator(-60.0f, 30.0f, 0.0f), FRotator(-50.0f, 210.0f, 0.0f) };
	for (int32 Index = 0; Index < 2; ++Index)
	{
		UDirectionalLightComponent* Light = NewObject<UDirectionalLightComponent>(this);
		Light->SetupAttachment(GetRootComponent());
		Light->SetIntensity(Intensities[Index]);
		Light->SetCastShadows(false);
		Light->SetRelativeRotation(Directions[Index]);
		Light->RegisterComponent();
	}

	// Above the middle of the grid, looking straight down
	const float Extent = TileSize * DFSim::FFactorySimulation::Width;
	Camera->SetRelativeLocation(FVector(Extent * 0.5f, DFSim::FFactorySimulation::Height * TileSize * 0.5f, 3000.0f));
	Camera->SetRelativeRotation(FRotator(-90.0f, -90.0f, 0.0f));
	Camera->SetOrthoWidth(Extent * 1.05f);
}

const DFSim::FFactorySimulation* ADFSimFactoryView::FindFactory() const
{
	const UWorld* World = GetWorld();
	const UDFSimSubsystem* Session = World != nullptr ? World->GetSubsystem<UDFSimSubsystem>() : nullptr;
	if (Session == nullptr || !Session->IsSessionRunning() || Session->GetClient()->GetConfig().SimVersion != DFSim::FFactorySimulation::Version)
	{
		return nullptr;
	}
	return static_cast<const DFSim::FFactorySimulation*>(Session->GetSimulation());
}

void ADFSimFactoryView::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const DFSim::FFactorySimulation* Factory = FindFactory();
	if (Factory == nullptr)
	{
		return;
	}
	if (!bSetUp)
	{
		SetUp();
	}
	if (!bViewSet)
	{
		if (APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
		{
			Controller->SetViewTarget(this);
			bViewSet = true;
		}
	}

	// Redraw when the simulation moved on; a restored snapshot can land on the tick drawn last, so the hash counts too
	const uint64 Hash = Factory->Hash();
	if (bDrawn && Factory->GetTick() == DrawnTick && Hash == DrawnHash)
	{
		return;
	}
	bDrawn = true;
	DrawnTick = Factory->GetTick();
	DrawnHash = Hash;

	DFSimView::FFactoryScene Scene;
	DFSimView::BuildFactoryScene(*Factory, TileSize, Scene);
	for (int32 Index = 0; Index < LayerMeshes.Num(); ++Index)
	{
		LayerMeshes[Index]->ClearInstances();
		LayerMeshes[Index]->AddInstances(Scene.Layers[Index], false, false);
	}
}
