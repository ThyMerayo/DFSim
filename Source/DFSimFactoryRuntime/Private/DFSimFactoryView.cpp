// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimFactoryView.h"

#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Debug/DebugDrawService.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "DFSimFactoryInput.h"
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
		FLinearColor(0.45f, 0.2f, 0.7f), // assembler
		FLinearColor(0.8f, 0.4f, 0.1f), // ore item
		FLinearColor(0.7f, 0.75f, 0.8f), // plate item
		FLinearColor(0.9f, 0.8f, 0.2f), // gear item
	};

	// The color of each player's marks, bright against every layer above
	const FLinearColor OwnerColors[DFSimView::MaxOwners] = {
		FLinearColor(1.0f, 0.15f, 0.15f), // red
		FLinearColor(0.15f, 1.0f, 0.2f), // green
		FLinearColor(0.2f, 0.4f, 1.0f), // blue
		FLinearColor(1.0f, 0.9f, 0.1f), // yellow
		FLinearColor(1.0f, 0.2f, 1.0f), // magenta
		FLinearColor(0.1f, 1.0f, 1.0f), // cyan
		FLinearColor(1.0f, 0.5f, 0.0f), // orange
		FLinearColor(1.0f, 1.0f, 1.0f), // white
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
	Camera->bConstrainAspectRatio = true;

	// A dark level would have the eye adaptation turn the colors to white: hold the exposure steady
	Camera->PostProcessBlendWeight = 1.0f;
	Camera->PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
	Camera->PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
	Camera->PostProcessSettings.AutoExposureMinBrightness = 1.0f;
	Camera->PostProcessSettings.AutoExposureMaxBrightness = 1.0f;}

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
	for (int32 Index = 0; Index < DFSimView::MaxOwners; ++Index)
	{
		UInstancedStaticMeshComponent* Marks = NewObject<UInstancedStaticMeshComponent>(this);
		Marks->SetStaticMesh(Cube);
		Marks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Marks->SetCastShadow(false);
		Marks->SetupAttachment(GetRootComponent());
		if (Base != nullptr)
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
			Material->SetVectorParameterValue(TEXT("Color"), OwnerColors[Index]);
			Marks->SetMaterial(0, Material);
		}
		Marks->RegisterComponent();
		OwnerMeshes.Add(Marks);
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
		// Only one light can be the one forward shading and fog use, and the engine warns on the screen about two that tie
		Light->ForwardShadingPriority = 1 - Index;
		Light->SetRelativeRotation(Directions[Index]);
		Light->RegisterComponent();
	}

	// Looking straight down from right above the actor, which sits in the middle of the grid: an orthographic view is moved to the view target's
	// place, so a camera off to the side of its own actor would be put back above it and the picture shifted. The meshes' own offset gives their
	// instances the grid's coordinates back
	const FVector Middle(TileSize * DFSim::FFactorySimulation::Width * 0.5f, TileSize * DFSim::FFactorySimulation::Height * 0.5f, 0.0f);
	SetActorLocation(Middle);
	for (UInstancedStaticMeshComponent* Layer : LayerMeshes)
	{
		Layer->SetRelativeLocation(-Middle);
	}
	for (UInstancedStaticMeshComponent* Marks : OwnerMeshes)
	{
		Marks->SetRelativeLocation(-Middle);
	}
	Camera->SetRelativeLocation(FVector(0.0f, 0.0f, 3000.0f));
	Camera->SetRelativeRotation(FRotator(-90.0f, -90.0f, 0.0f));
	Fit();
	CursorDrawHandle = UDebugDrawService::Register(TEXT("Game"), FDebugDrawDelegate::CreateUObject(this, &ADFSimFactoryView::DrawCursor));
}

void ADFSimFactoryView::EndPlay(const EEndPlayReason::Type Reason)
{
	if (CursorDrawHandle.IsValid())
	{
		UDebugDrawService::Unregister(CursorDrawHandle);
		CursorDrawHandle.Reset();
	}
	Super::EndPlay(Reason);
}

void ADFSimFactoryView::HoverAt(int32 X, int32 Y)
{
	bHover = true;
	bHoverForced = true;
	HoverX = X;
	HoverY = Y;
}

void ADFSimFactoryView::DrawCursor(UCanvas* Canvas, APlayerController* Controller)
{
	if (!bHover || Canvas == nullptr || Controller == nullptr || Controller != UGameplayStatics::GetPlayerController(this, 0))
	{
		return;
	}
	// Above the tallest building, so the frame is never hidden by one
	const float Height = 100.0f * TileSize / 100.0f;
	FVector Corners[4];
	DFSimView::TileCorners(HoverX, HoverY, TileSize, Corners, Height);
	FVector From;
	FVector To;
	DFSimView::FacingLine(HoverX, HoverY, Heading, TileSize, From, To, Height);

	auto Line = [&](const FVector& A, const FVector& B) {
		FVector2D ScreenA;
		FVector2D ScreenB;
		if (Controller->ProjectWorldLocationToScreen(A, ScreenA) && Controller->ProjectWorldLocationToScreen(B, ScreenB))
		{
			FCanvasLineItem Item(ScreenA, ScreenB);
			Item.SetColor(FLinearColor(1.0f, 0.9f, 0.2f));
			Item.LineThickness = 3.0f;
			Canvas->DrawItem(Item);
		}
	};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Line(Corners[Index], Corners[(Index + 1) % 4]);
	}
	Line(From, To);
}

void ADFSimFactoryView::Fit()
{
	// The whole grid, with a margin, in the shorter side of the window: an orthographic width is the horizontal extent, so a window wider than
	// tall needs it widened by the aspect ratio to keep the grid's height in view
	FVector2D Size = FVector2D::ZeroVector;
	if (GEngine != nullptr && GEngine->GameViewport != nullptr)
	{
		GEngine->GameViewport->GetViewportSize(Size);
	}
	const float Aspect = Size.X > 1.0 && Size.Y > 1.0 ? static_cast<float>(Size.X / Size.Y) : 16.0f / 9.0f;
	const float Extent = TileSize * DFSim::FFactorySimulation::Width;
	Camera->SetAspectRatio(Aspect);
	Camera->SetOrthoWidth(Extent * 1.05f * FMath::Max(1.0f, Aspect));
}

void ADFSimFactoryView::HandleInput(APlayerController& Controller)
{
	Controller.bShowMouseCursor = true;

	const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
	const DFSim::EBuilding Buildings[] = { DFSim::EBuilding::Belt, DFSim::EBuilding::Miner, DFSim::EBuilding::Furnace, DFSim::EBuilding::Chest, DFSim::EBuilding::Assembler };
	bool bChanged = false;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Digits); ++Index)
	{
		if (Controller.WasInputKeyJustPressed(Digits[Index]))
		{
			Selected = Buildings[Index];
			bChanged = true;
		}
	}
	if (Controller.WasInputKeyJustPressed(EKeys::R))
	{
		Heading = DFSimView::Rotated(Heading);
		bChanged = true;
	}

	// The tile under the mouse, if the mouse is over the grid; a forced cursor stays until the mouse is over a tile of its own
	int32 X = 0;
	int32 Y = 0;
	bool bOver = false;
	FVector Origin;
	FVector Direction;
	FVector Ground;
	if (Controller.DeprojectMousePositionToWorld(Origin, Direction) && DFSimView::RayToGround(Origin, Direction, Ground))
	{
		bOver = DFSimView::TileAt(Ground, TileSize, X, Y);
	}
	if (bOver)
	{
		bHoverForced = false;
		bHover = true;
		HoverX = X;
		HoverY = Y;
	}
	else if (!bHoverForced)
	{
		bHover = false;
	}

	if (bOver)
	{
		UDFSimSubsystem* Session = GetWorld()->GetSubsystem<UDFSimSubsystem>();
		if (Controller.WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			(void)Session->QueueCommand(DFSimView::PlaceCommand(X, Y, Selected, Heading));
		}
		if (Controller.WasInputKeyJustPressed(EKeys::RightMouseButton))
		{
			(void)Session->QueueCommand(DFSimView::RemoveCommand(X, Y));
		}
	}
	if (bChanged || !bHelpShown)
	{
		bHelpShown = true;
		ShowHelp();
	}
}

void ADFSimFactoryView::ShowHelp() const
{
	static const TCHAR* const Names[] = { TEXT("nothing"), TEXT("belt"), TEXT("miner"), TEXT("furnace"), TEXT("chest"), TEXT("assembler") };
	static const TCHAR* const Ways[] = { TEXT("east"), TEXT("north"), TEXT("west"), TEXT("south") };
	if (GEngine != nullptr)
	{
		GEngine->AddOnScreenDebugMessage(7731, 3600.0f, FColor::Yellow,
			FString::Printf(TEXT("Building: %s facing %s   [1-5] belt, miner, furnace, chest, assembler   [R] turn   [left click] place   [right click] remove"), Names[static_cast<int32>(Selected)], Ways[static_cast<int32>(Heading)]));
	}
}

void ADFSimFactoryView::ShowStatus(const DFSim::FFactorySimulation& Factory) const
{
	const UDFSimSubsystem* Session = GetWorld()->GetSubsystem<UDFSimSubsystem>();
	if (GEngine == nullptr || Session == nullptr || Session->GetClient() == nullptr)
	{
		return;
	}
	const DFSim::FLockstepClient& Client = *Session->GetClient();
	const uint16 Local = Client.GetConfig().LocalPlayer;
	if (Client.IsHalted())
	{
		GEngine->AddOnScreenDebugMessage(7732, 1.0f, FColor::Red,
			FString::Printf(TEXT("Player %d: DESYNC at tick %u, the peers no longer agree and the game is halted (see the log)"), Local, Client.GetTick()));
		return;
	}
	GEngine->AddOnScreenDebugMessage(7732, 1.0f, OwnerColors[Local % DFSimView::MaxOwners].ToFColor(true),
		FString::Printf(TEXT("Player %d of %d   tick %u   peers agree through tick %u   %d buildings"), Local, Client.GetConfig().PlayerCount, Client.GetTick(), Client.GetDesyncDetector().VerifiedTick(),
			Factory.CountBuildings()));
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
	Fit();
	ShowStatus(*Factory);
	if (APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
	{
		// The game mode gives a player a pawn and its view when they connect, which on a client is some time after this view exists: so it is
		// taken back whenever it is not ours
		if (Controller->GetViewTarget() != this)
		{
			Controller->SetViewTarget(this);
		}
		HandleInput(*Controller);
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
	for (int32 Index = 0; Index < OwnerMeshes.Num(); ++Index)
	{
		OwnerMeshes[Index]->ClearInstances();
		OwnerMeshes[Index]->AddInstances(Scene.Owners[Index], false, false);
	}
}
