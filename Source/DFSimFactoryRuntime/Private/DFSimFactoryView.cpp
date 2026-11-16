// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimFactoryView.h"

#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Debug/DebugDrawService.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "DFSimContentAssets.h"
#include "DFSimContentCompiler.h"
#include "DFSimContentSession.h"
#include "DFSimFactoryInput.h"
#include "DFSimSubsystem.h"

namespace
{
	// The color of each layer, in DFSimView::ELayer order
	const FLinearColor LayerColors[static_cast<int32>(DFSimView::ELayer::Count)] = {
		FLinearColor(0.04f, 0.05f, 0.05f), // ground
		FLinearColor(0.35f, 0.15f, 0.04f), // ore
		FLinearColor(0.9f, 0.9f, 0.3f),	   // arrow
		FLinearColor(0.1f, 0.8f, 0.2f),	   // gauge
	};

	// The color of a kind of structure that has no art, by runtime index from 1: the base game's belt, miner, furnace, chest and assembler, then others that go round
	const FLinearColor KindColors[] = {
		FLinearColor(0.18f, 0.2f, 0.25f), // belt
		FLinearColor(0.7f, 0.25f, 0.05f), // miner
		FLinearColor(0.8f, 0.08f, 0.04f), // furnace
		FLinearColor(0.1f, 0.4f, 0.7f),	  // chest
		FLinearColor(0.45f, 0.2f, 0.7f),  // assembler
		FLinearColor(0.1f, 0.5f, 0.2f),
		FLinearColor(0.6f, 0.5f, 0.1f),
		FLinearColor(0.5f, 0.15f, 0.35f),
	};

	// The color of a kind of item, by runtime index from 1: the base game's ore, plate and gear, then others that go round
	const FLinearColor ItemColors[] = {
		FLinearColor(0.8f, 0.4f, 0.1f),	 // ore
		FLinearColor(0.7f, 0.75f, 0.8f), // plate
		FLinearColor(0.9f, 0.8f, 0.2f),	 // gear
		FLinearColor(0.3f, 0.8f, 0.4f),
		FLinearColor(0.4f, 0.6f, 0.9f),
		FLinearColor(0.9f, 0.5f, 0.7f),
	};

	UInstancedStaticMeshComponent* MakeMeshComponent(AActor& Owner, UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(&Owner);
		Component->SetStaticMesh(Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(false);
		Component->SetupAttachment(Owner.GetRootComponent());
		if (Material != nullptr)
		{
			Component->SetMaterial(0, Material);
		}
		Component->RegisterComponent();
		return Component;
	}

	// How far the player's crosshair reaches, in tiles, how fast they walk and how high their eye is, in tiles a second and tiles
	constexpr float ReachTiles = 14.0f;
	constexpr float WalkTilesPerSecond = 6.0f;
	constexpr float EyeTiles = 1.7f;

	// Degrees of turn for each count the mouse moves
	constexpr float LookSensitivity = 0.5f;

	// The color of each player's marks, bright against every layer above
	const FLinearColor OwnerColors[DFSimView::MaxOwners] = {
		FLinearColor(1.0f, 0.15f, 0.15f), // red
		FLinearColor(0.15f, 1.0f, 0.2f),  // green
		FLinearColor(0.2f, 0.4f, 1.0f),	  // blue
		FLinearColor(1.0f, 0.9f, 0.1f),	  // yellow
		FLinearColor(1.0f, 0.2f, 1.0f),	  // magenta
		FLinearColor(0.1f, 1.0f, 1.0f),	  // cyan
		FLinearColor(1.0f, 0.5f, 0.0f),	  // orange
		FLinearColor(1.0f, 1.0f, 1.0f),	  // white
	};
} // namespace

ADFSimFactoryView::ADFSimFactoryView()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->SetProjectionMode(ECameraProjectionMode::Perspective);
	Camera->SetFieldOfView(90.0f);

	// A dark level would have the eye adaptation turn the colors to white: hold the exposure steady
	Camera->PostProcessBlendWeight = 1.0f;
	Camera->PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
	Camera->PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
	Camera->PostProcessSettings.AutoExposureMinBrightness = 1.0f;
	Camera->PostProcessSettings.AutoExposureMaxBrightness = 1.0f;
}

void ADFSimFactoryView::SetUp(const DFSim::FFactorySimulation& Factory)
{
	bSetUp = true;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const auto Colored = [&](const FLinearColor& Color) -> UMaterialInterface* {
		if (Base == nullptr)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		return Material;
	};

	for (int32 Index = 0; Index < static_cast<int32>(DFSimView::ELayer::Count); ++Index)
	{
		LayerMeshes.Add(MakeMeshComponent(*this, Cube, Colored(LayerColors[Index])));
	}

	// The art of each kind: the structure asset with the kind's id in the kind's own pack (the base game's or a mod's), which gives a mesh and a material, or
	// nothing, which leaves a colored block. The packs are the ones the kinds come from, found as the session found them
	const DFSim::FContent& Content = Factory.GetContent();
	TMap<TPair<uint64, int32>, const UDFSimStructureDef*> Assets;
	const auto AddPack = [&](UDFSimContentPack* Found) {
		if (Found == nullptr)
		{
			return;
		}
		Packs.Add(Found);
		for (const UDFSimStructureDef* Structure : Found->Structures)
		{
			if (Structure != nullptr)
			{
				Assets.Add(TPair<uint64, int32>(Found->PackId, Structure->Id), Structure);
			}
		}
	};
	AddPack(LoadObject<UDFSimContentPack>(nullptr, DFSimContent::BasePackPath));
	TSet<uint64> Seen;
	Seen.Add(0);
	for (int32 Kind = 1; Kind <= Content.Num(); ++Kind)
	{
		const uint64 PackId = Content.GetDef(static_cast<uint32>(Kind)).Pack;
		if (!Seen.Contains(PackId))
		{
			Seen.Add(PackId);
			AddPack(const_cast<UDFSimContentPack*>(DFSimContent::FindModPack(PackId)));
		}
	}
	Looks = DFSimView::MakeKindLooks(Content);
	KindMeshes.Add(nullptr);
	KindNames.Add(TEXT("nothing"));
	for (int32 Kind = 1; Kind <= Content.Num(); ++Kind)
	{
		const DFSim::FStructureDef& Def = Content.GetDef(static_cast<uint32>(Kind));
		const UDFSimStructureDef* const* Found = Assets.Find(TPair<uint64, int32>(Def.Pack, static_cast<int32>(Def.Id)));
		const UDFSimStructureDef* Asset = Found != nullptr ? *Found : nullptr;
		UStaticMesh* Mesh = Asset != nullptr ? Asset->Mesh.LoadSynchronous() : nullptr;
		UMaterialInterface* Material = Asset != nullptr ? Asset->Material.LoadSynchronous() : nullptr;
		if (Mesh != nullptr)
		{
			// The mesh is made to the size of a tile, so its top is its highest point in percent of a tile
			Looks[Kind].bBlock = false;
			Looks[Kind].Top = Mesh->GetBounds().Origin.Z + Mesh->GetBounds().BoxExtent.Z;
			KindMeshes.Add(MakeMeshComponent(*this, Mesh, Material));
		}
		else
		{
			KindMeshes.Add(MakeMeshComponent(*this, Cube, Material != nullptr ? Material : Colored(KindColors[(Kind - 1) % UE_ARRAY_COUNT(KindColors)])));
		}
		KindNames.Add(Asset != nullptr && !Asset->DisplayName.IsEmpty() ? Asset->DisplayName.ToString().ToLower() : FString::Printf(TEXT("kind %d"), Kind));
	}
	ItemMeshes.Add(nullptr);
	for (int32 Item = 1; Item <= Content.NumItems(); ++Item)
	{
		ItemMeshes.Add(MakeMeshComponent(*this, Cube, Colored(ItemColors[(Item - 1) % UE_ARRAY_COUNT(ItemColors)])));
	}

	for (int32 Index = 0; Index < DFSimView::MaxOwners; ++Index)
	{
		OwnerMeshes.Add(MakeMeshComponent(*this, Cube, Colored(OwnerColors[Index])));
	}

	// The ghost is see-through where the engine has a material for it (a plain tint where it has not), green for a place that takes the structure and red for one
	// that refuses it
	UMaterialInterface* Clear = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"));
	const auto Tinted = [&](const FLinearColor& Color) -> UMaterialInterface* {
		UMaterialInterface* Parent = Clear != nullptr ? Clear : Base;
		if (Parent == nullptr)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Parent, this);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		return Material;
	};
	GhostCan = Tinted(FLinearColor(0.1f, 1.0f, 0.3f, 0.45f));
	GhostCannot = Tinted(FLinearColor(1.0f, 0.1f, 0.1f, 0.45f));
	GhostPending = Tinted(FLinearColor(0.3f, 0.6f, 1.0f, 0.5f));
	Ghost = NewObject<UStaticMeshComponent>(this);
	Ghost->SetStaticMesh(Cube);
	Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ghost->SetCastShadow(false);
	Ghost->SetupAttachment(GetRootComponent());
	Ghost->SetVisibility(false);
	Ghost->RegisterComponent();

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
	for (UInstancedStaticMeshComponent* Kind : KindMeshes)
	{
		if (Kind != nullptr)
		{
			Kind->SetRelativeLocation(-Middle);
		}
	}
	for (UInstancedStaticMeshComponent* Item : ItemMeshes)
	{
		if (Item != nullptr)
		{
			Item->SetRelativeLocation(-Middle);
		}
	}
	for (UInstancedStaticMeshComponent* Marks : OwnerMeshes)
	{
		Marks->SetRelativeLocation(-Middle);
	}
	Eye = FVector(Middle.X, Middle.Y, DFSimView::GroundHeightAt(Factory.GetTerrain(), Middle.X, Middle.Y, TileSize) + EyeTiles * TileSize);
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
	// A forced cursor is a mouse over the grid, so the view is the one the mouse picks in
	Mode = EViewMode::TopDown;
	bHover = true;
	bHoverForced = true;
	bHoverOnSurface = false;
	HoverX = X;
	HoverY = Y;
}

void ADFSimFactoryView::DrawCursor(UCanvas* Canvas, APlayerController* Controller)
{
	if (Canvas == nullptr || Controller == nullptr || Controller != UGameplayStatics::GetPlayerController(this, 0))
	{
		return;
	}
	// Above the tallest building on the tile, so the frame is never hidden by one
	const DFSim::FFactorySimulation* Factory = FindFactory();
	const float Floor = bHoverOnSurface ? HoverSurfaceLevel * TileSize : (Factory != nullptr ? DFSimView::GroundHeightAt(Factory->GetTerrain(), (HoverX + 0.5f) * TileSize, (HoverY + 0.5f) * TileSize, TileSize) : 0.0f);
	const float Height = TileSize + Floor;
	FVector Corners[4];
	DFSimView::TileCorners(HoverX, HoverY, TileSize, Corners, Height);
	FVector From;
	FVector To;
	DFSimView::FacingLine(HoverX, HoverY, Heading, TileSize, From, To, Height);

	if (Mode == EViewMode::FirstPerson)
	{
		// The crosshair, in the middle of the screen
		const FVector2D Middle(Canvas->SizeX * 0.5f, Canvas->SizeY * 0.5f);
		const float Arm = 8.0f;
		for (const FVector2D& Way : { FVector2D(1.0f, 0.0f), FVector2D(0.0f, 1.0f) })
		{
			FCanvasLineItem Cross(Middle - Way * Arm, Middle + Way * Arm);
			Cross.SetColor(FLinearColor::White);
			Cross.LineThickness = 2.0f;
			Canvas->DrawItem(Cross);
		}
	}
	if (!bHover)
	{
		return;
	}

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

void ADFSimFactoryView::ApplyMode(APlayerController& Controller)
{
	bModeApplied = true;
	if (Mode == EViewMode::TopDown)
	{
		// Looking straight down from right above the actor, which sits in the middle of the grid, with the mouse free to pick
		Camera->SetProjectionMode(ECameraProjectionMode::Orthographic);
		Camera->bConstrainAspectRatio = true;
		Camera->SetRelativeLocation(FVector(0.0f, 0.0f, 3000.0f));
		Camera->SetRelativeRotation(FRotator(-90.0f, -90.0f, 0.0f));
		Fit();
		Controller.bShowMouseCursor = true;
		Controller.SetInputMode(FInputModeGameAndUI());
	}
	else
	{
		Camera->SetProjectionMode(ECameraProjectionMode::Perspective);
		Camera->bConstrainAspectRatio = false;
		Controller.bShowMouseCursor = false;
		Controller.SetInputMode(FInputModeGameOnly());
	}
	bHelpShown = false;
}

void ADFSimFactoryView::Walk(APlayerController& Controller, float DeltaSeconds)
{
	float Right = 0.0f;
	float Up = 0.0f;
	Controller.GetInputMouseDelta(Right, Up);
	Yaw = FMath::UnwindDegrees(Yaw + Right * LookSensitivity);
	Pitch = DFSimView::ClampedPitch(Pitch + Up * LookSensitivity);

	const auto Held = [&](const FKey& Key) { return Controller.IsInputKeyDown(Key) ? 1.0f : 0.0f; };
	const FVector2D Walked = DFSimView::Walked(FVector2D(Eye.X, Eye.Y), Yaw, Held(EKeys::W) - Held(EKeys::S), Held(EKeys::D) - Held(EKeys::A), WalkTilesPerSecond * TileSize, DeltaSeconds, TileSize);
	// The eye keeps its height above the ground it walks on
	const DFSim::FFactorySimulation* Factory = FindFactory();
	Eye = FVector(Walked.X, Walked.Y, (Factory != nullptr ? DFSimView::GroundHeightAt(Factory->GetTerrain(), Walked.X, Walked.Y, TileSize) : 0.0f) + EyeTiles * TileSize);
	Camera->SetWorldLocationAndRotation(Eye, FRotator(Pitch, Yaw, 0.0f));
}

void ADFSimFactoryView::ShowGhost(const DFSim::FFactorySimulation& Factory)
{
	const bool bShown = bHover && KindMeshes.IsValidIndex(Selected) && KindMeshes[Selected] != nullptr && Looks.IsValidIndex(Selected);
	Ghost->SetVisibility(bShown);
	if (!bShown)
	{
		return;
	}
	UStaticMesh* Mesh = KindMeshes[Selected]->GetStaticMesh();
	if (Ghost->GetStaticMesh() != Mesh)
	{
		Ghost->SetStaticMesh(Mesh);
	}
	// What the simulation would say to the command that a click would send now
	const int32 Level = bHoverOnSurface ? HoverSurfaceLevel : DFSimView::PlacementLevel(Factory, HoverX, HoverY, static_cast<int32>(Selected), static_cast<int32>(Heading));
	const bool bCan = Factory.CheckPlace(HoverX, HoverY, static_cast<int32>(Selected), static_cast<int32>(Heading), Level) == DFSim::EFactoryResult::Done;
	UMaterialInterface* Material = bCan ? GhostCan.Get() : GhostCannot.Get();
	for (int32 Slot = 0; Slot < Ghost->GetNumMaterials(); ++Slot)
	{
		Ghost->SetMaterial(Slot, Material);
	}
	const DFSim::FStructureDef& Def = Factory.GetContent().GetDef(static_cast<uint32>(Selected));
	const DFSim::FCellBox Box = Factory.BoxFor(HoverX, HoverY, static_cast<int32>(Selected), static_cast<int32>(Heading), Level);
	Ghost->SetWorldTransform(DFSimView::GhostTransform(Looks[Selected], Def, Box, Heading, TileSize, DFSimView::BoxBase(Factory.GetTerrain(), Box, TileSize)));
}

void ADFSimFactoryView::ShowPending(const DFSim::FFactorySimulation& Factory)
{
	// What has run is in the world, built or refused, and what is drawn from then on is the world
	Pending.Settle(Factory.GetTick());
	const TArray<DFSimView::FPendingPlacement>& Placements = Pending.Get();
	for (int32 Index = 0; Index < Placements.Num() || Index < PendingGhosts.Num(); ++Index)
	{
		const bool bShown = Index < Placements.Num() && KindMeshes.IsValidIndex(Placements[Index].Kind) && KindMeshes[Placements[Index].Kind] != nullptr && Looks.IsValidIndex(Placements[Index].Kind)
			&& Factory.GetContent().IsKind(Placements[Index].Kind);
		if (Index >= PendingGhosts.Num())
		{
			if (!bShown)
			{
				continue;
			}
			UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(this);
			Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Made->SetCastShadow(false);
			Made->SetupAttachment(GetRootComponent());
			Made->RegisterComponent();
			PendingGhosts.Add(Made);
		}
		UStaticMeshComponent* Component = PendingGhosts[Index];
		Component->SetVisibility(bShown);
		if (!bShown)
		{
			continue;
		}
		const DFSimView::FPendingPlacement& Placement = Placements[Index];
		UStaticMesh* Mesh = KindMeshes[Placement.Kind]->GetStaticMesh();
		if (Component->GetStaticMesh() != Mesh)
		{
			Component->SetStaticMesh(Mesh);
		}
		for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
		{
			Component->SetMaterial(Slot, GhostPending.Get());
		}
		const DFSim::FStructureDef& Def = Factory.GetContent().GetDef(Placement.Kind);
		const DFSim::FCellBox Box = Factory.BoxFor(Placement.X, Placement.Y, static_cast<int32>(Placement.Kind), static_cast<int32>(Placement.Direction), Placement.Level);
		Component->SetWorldTransform(DFSimView::GhostTransform(Looks[Placement.Kind], Def, Box, Placement.Direction, TileSize, DFSimView::BoxBase(Factory.GetTerrain(), Box, TileSize)));
	}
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

void ADFSimFactoryView::HandleInput(APlayerController& Controller, float DeltaSeconds)
{
	if (Controller.WasInputKeyJustPressed(EKeys::Tab))
	{
		Mode = Mode == EViewMode::FirstPerson ? EViewMode::TopDown : EViewMode::FirstPerson;
		bModeApplied = false;
		bHover = false;
		bHoverForced = false;
	}
	if (!bModeApplied)
	{
		ApplyMode(Controller);
	}

	const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
	bool bChanged = false;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Digits); ++Index)
	{
		// The digits pick the kinds by their runtime index, as many as the content has
		if (Index + 1 < KindNames.Num() && Controller.WasInputKeyJustPressed(Digits[Index]))
		{
			Selected = static_cast<DFSim::KindIndex>(Index + 1);
			bChanged = true;
		}
	}
	if (Controller.WasInputKeyJustPressed(EKeys::R))
	{
		Heading = DFSimView::Rotated(Heading);
		bChanged = true;
	}

	// The tile under the crosshair, or under the mouse from above, if it is over the grid; a forced cursor stays until the mouse is over a tile of its own
	DFSimView::FAim Aim;
	bool bOver = false;
	// The ray meets the ground where it is drawn, so on a hill the tile picked is the one under the crosshair or the mouse, not the one the flat plane would give
	const DFSim::FFactorySimulation* Factory = FindFactory();
	if (Mode == EViewMode::FirstPerson)
	{
		Walk(Controller, DeltaSeconds);
		bOver = Factory != nullptr && DFSimView::AimAt(*Factory, Camera->GetComponentLocation(), Camera->GetForwardVector(), TileSize, ReachTiles * TileSize, Aim);
	}
	else
	{
		FVector Origin;
		FVector Direction;
		bOver = Factory != nullptr && Controller.DeprojectMousePositionToWorld(Origin, Direction) && DFSimView::AimAt(*Factory, Origin, Direction, TileSize, 1.0e9f, Aim);
	}
	if (bOver)
	{
		bHoverForced = false;
		bHover = true;
		HoverX = Aim.X;
		HoverY = Aim.Y;
		// The level a click would place at: the surface aimed at, or the ground's, or where a belt that may hang is held (the view draws the frame and the ghost there)
		HoverSurfaceLevel = Factory != nullptr ? DFSimView::PlaceLevelAt(*Factory, Aim.X, Aim.Y, static_cast<int32>(Selected), static_cast<int32>(Heading), Aim.bOnSurface, Aim.SurfaceLevel) : Aim.SurfaceLevel;
		bHoverOnSurface = Aim.bOnSurface || (Factory != nullptr && HoverSurfaceLevel != DFSimView::PlacementLevel(*Factory, Aim.X, Aim.Y, static_cast<int32>(Selected), static_cast<int32>(Heading)));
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
			const int32 Level = Factory != nullptr ? DFSimView::PlaceLevelAt(*Factory, Aim.X, Aim.Y, static_cast<int32>(Selected), static_cast<int32>(Heading), Aim.bOnSurface, Aim.SurfaceLevel) : 0;
			// A click the simulation would refuse now is not shown as on its way
			const bool bCan = Factory != nullptr && Factory->CheckPlace(Aim.X, Aim.Y, static_cast<int32>(Selected), static_cast<int32>(Heading), Level) == DFSim::EFactoryResult::Done;
			const bool bQueued = Session->QueueCommand(DFSimView::PlaceCommand(Aim.X, Aim.Y, static_cast<DFSim::EBuilding>(Selected), Heading, Level));
			if (bQueued && bCan)
			{
				// The command goes in the next message, which is for the tick the client has next to send, and runs when the simulation gets there
				DFSimView::FPendingPlacement Placement;
				Placement.X = Aim.X;
				Placement.Y = Aim.Y;
				Placement.Level = Level;
				Placement.Kind = Selected;
				Placement.Direction = Heading;
				Placement.ExecuteTick = Session->GetClient()->GetNextIssue();
				Pending.Add(Placement);
			}
			if (bQueued && !bClickPending)
			{
				// The first placement not yet seen standing is timed
				bClickPending = Factory != nullptr;
				ClickAt = FPlatformTime::Seconds();
				ClickX = Aim.X;
				ClickY = Aim.Y;
				ClickLevel = Level;
				ClickKind = Factory != nullptr ? Factory->GetTile(Aim.X, Aim.Y, Level).Building : 0;
			}
		}
		if (Controller.WasInputKeyJustPressed(EKeys::RightMouseButton))
		{
			Session->QueueCommand(DFSimView::RemoveCommand(Aim.TargetX, Aim.TargetY, Aim.TargetLevel));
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
	static const TCHAR* const Ways[] = { TEXT("east"), TEXT("north"), TEXT("west"), TEXT("south") };
	if (GEngine != nullptr && KindNames.IsValidIndex(Selected))
	{
		FString Keys;
		for (int32 Kind = 1; Kind < KindNames.Num() && Kind <= 9; ++Kind)
		{
			Keys += FString::Printf(TEXT("%s%s"), Kind > 1 ? TEXT(", ") : TEXT(""), *KindNames[Kind]);
		}
		GEngine->AddOnScreenDebugMessage(7731, 3600.0f, FColor::Yellow,
			FString::Printf(TEXT("Building: %s facing %s   [1-%d] %s   [R] turn   [left click] place   [right click] remove   [Tab] %s"), *KindNames[Selected], Ways[static_cast<int32>(Heading)],
				FMath::Min(9, KindNames.Num() - 1), *Keys, Mode == EViewMode::FirstPerson ? TEXT("look from above (WASD walk, mouse looks)") : TEXT("walk around")));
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
		GEngine->AddOnScreenDebugMessage(
			7732, 1.0f, FColor::Red, FString::Printf(TEXT("Player %d: DESYNC at tick %u, the peers no longer agree and the game is halted (see the log)"), Local, Client.GetTick()));
		return;
	}
	GEngine->AddOnScreenDebugMessage(7732, 1.0f, OwnerColors[Local % DFSimView::MaxOwners].ToFColor(true),
		FString::Printf(TEXT("Player %d of %d   tick %u   peers agree through tick %u   %d buildings   %.0f fps   %.0f of %d ticks/s   last build %s"), Local, Client.GetConfig().PlayerCount,
			Client.GetTick(), Client.GetDesyncDetector().VerifiedTick(), Factory.CountBuildings(), Fps, TicksPerSecond, static_cast<int32>(Client.GetConfig().TickRate),
			LastBuildMs < 0.0f ? *FString(TEXT("-")) : *FString::Printf(TEXT("%.0f ms"), LastBuildMs)));
}

void ADFSimFactoryView::Measure(const DFSim::FFactorySimulation& Factory, float DeltaSeconds)
{
	const double Now = FPlatformTime::Seconds();
	Fps = FMath::Lerp(Fps, DeltaSeconds > 0.0f ? 1.0f / DeltaSeconds : Fps, Fps > 0.0f ? 0.05f : 1.0f);
	if (Now - RateSince >= 1.0)
	{
		TicksPerSecond = RateSince > 0.0 && Factory.GetTick() >= RateTick ? static_cast<float>((Factory.GetTick() - RateTick) / (Now - RateSince)) : 0.0f;
		RateSince = Now;
		RateTick = Factory.GetTick();
	}
	if (bClickPending)
	{
		if (Factory.GetTile(ClickX, ClickY, ClickLevel).Building != ClickKind)
		{
			LastBuildMs = static_cast<float>((Now - ClickAt) * 1000.0);
			bClickPending = false;
		}
		else if (Now - ClickAt > 5.0)
		{
			// Refused (taken, no ore), or lost: not a time
			bClickPending = false;
		}
	}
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
		SetUp(*Factory);
	}
	if (Mode == EViewMode::TopDown)
	{
		Fit();
	}
	Measure(*Factory, DeltaSeconds);
	ShowStatus(*Factory);
	if (APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0))
	{
		// The game mode gives a player a pawn and its view when they connect, which on a client is some time after this view exists: so it is
		// taken back whenever it is not ours
		if (Controller->GetViewTarget() != this)
		{
			Controller->SetViewTarget(this);
		}
		HandleInput(*Controller, DeltaSeconds);
	}
	ShowGhost(*Factory);
	ShowPending(*Factory);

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
	DFSimView::BuildFactoryScene(*Factory, TileSize, Looks, Scene);
	for (int32 Index = 0; Index < LayerMeshes.Num(); ++Index)
	{
		LayerMeshes[Index]->ClearInstances();
		LayerMeshes[Index]->AddInstances(Scene.Layers[Index], false, false);
	}
	for (int32 Kind = 1; Kind < KindMeshes.Num(); ++Kind)
	{
		KindMeshes[Kind]->ClearInstances();
		KindMeshes[Kind]->AddInstances(Scene.GetKind(static_cast<uint32>(Kind)), false, false);
	}
	for (int32 Item = 1; Item < ItemMeshes.Num(); ++Item)
	{
		ItemMeshes[Item]->ClearInstances();
		ItemMeshes[Item]->AddInstances(Scene.GetItem(static_cast<uint32>(Item)), false, false);
	}
	for (int32 Index = 0; Index < OwnerMeshes.Num(); ++Index)
	{
		OwnerMeshes[Index]->ClearInstances();
		OwnerMeshes[Index]->AddInstances(Scene.Owners[Index], false, false);
	}
}
