// Copyright Diego Merayo Merayo. All Rights Reserved

#include "DFSimCreateSampleModCommandlet.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/DataValidation.h"

#include "DFSimAssetMaking.h"
#include "DFSimBaseMeshes.h"
#include "DFSimContentAssets.h"
#include "DFSimContentCompiler.h"

DEFINE_LOG_CATEGORY_STATIC(LogDFSimSampleMod, Log, All);

int32 UDFSimCreateSampleModCommandlet::Main(const FString& Params)
{
	using namespace DFSimAssetMaking;

	FString Error;
	const UDFSimContentPack* BasePack = LoadObject<UDFSimContentPack>(nullptr, DFSimContent::BasePackPath);
	const UDFSimItemDef* Plate = LoadObject<UDFSimItemDef>(nullptr, TEXT("/DFSim/Base/Items/DA_Plate.DA_Plate"));
	if (BasePack == nullptr || Plate == nullptr)
	{
		UE_LOG(LogDFSimSampleMod, Error, TEXT("The base game's pack and its plate are needed, and could not be loaded"));
		return 1;
	}

	// The pack first, since it is what makes the registry of the mod, with the pack id
	UDFSimContentPack* Pack = Make<UDFSimContentPack>(TEXT("/DFSim/SampleMod/DA_SampleModPack"), TEXT("DA_SampleModPack"));
	if (!Pack->AssignPackId(Error))
	{
		UE_LOG(LogDFSimSampleMod, Error, TEXT("%s"), *Error);
		return 1;
	}

	// An item the base game does not have
	UDFSimItemDef* Steel = Make<UDFSimItemDef>(TEXT("/DFSim/SampleMod/Items/DA_Steel"), TEXT("DA_Steel"));
	Steel->StackSize = 50;
	Steel->DisplayName = FText::FromString(TEXT("Steel"));

	// A recipe that takes the base game's plates: two of them make one steel in two seconds
	UDFSimRecipeDef* CastSteel = Make<UDFSimRecipeDef>(TEXT("/DFSim/SampleMod/Recipes/DA_CastSteel"), TEXT("DA_CastSteel"));
	CastSteel->Ticks = 40;
	CastSteel->Inputs.Reset();
	CastSteel->Outputs.Reset();
	FDFSimRecipeLine& In = CastSteel->Inputs.AddDefaulted_GetRef();
	In.Item = const_cast<UDFSimItemDef*>(Plate);
	In.Amount = 2;
	FDFSimRecipeLine& Out = CastSteel->Outputs.AddDefaulted_GetRef();
	Out.Item = Steel;
	Out.Amount = 1;

	// The structure that works it, which hands steel on as the base game's furnace does
	UDFSimStructureDef* Foundry = Make<UDFSimStructureDef>(TEXT("/DFSim/SampleMod/Structures/DA_Foundry"), TEXT("DA_Foundry"));
	Foundry->DisplayName = FText::FromString(TEXT("Foundry"));
	Foundry->bRequiresOre = false;
	Foundry->Machine.Recipe = CastSteel;
	Foundry->Machine.InputLimit = 4;
	Foundry->Machine.OutputLimit = 4;
	Foundry->Machine.HandOnInterval = 4;

	// Its art: a mesh of its own, drawn with the base game's vertex color material
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/DFSim/Base/Materials/M_BaseVertexColor.M_BaseVertexColor"));
	UStaticMesh* Mesh = Make<UStaticMesh>(TEXT("/DFSim/SampleMod/Meshes/SM_Foundry"), TEXT("SM_Foundry"));
	if (Material == nullptr || !DFSimBaseMeshes::SetUpFoundryMesh(*Mesh, Material))
	{
		UE_LOG(LogDFSimSampleMod, Error, TEXT("The foundry's mesh could not be made (the base game's material is needed)"));
		return 1;
	}
	Foundry->Mesh = Mesh;
	Foundry->Material = Material;

	// A floor: a structure that does nothing but have a surface, three by three and a level tall, for others to stand on (a structure built a level above the ground
	// goes on the surface under it). Its mesh is a block with a lighter top plate.
	UDFSimStructureDef* Floor = Make<UDFSimStructureDef>(TEXT("/DFSim/SampleMod/Structures/DA_Floor"), TEXT("DA_Floor"));
	Floor->DisplayName = FText::FromString(TEXT("Floor"));
	Floor->bRequiresOre = false;
	Floor->Width = 3;
	Floor->Depth = 3;
	Floor->Height = 1;
	Floor->bSurface = true;
	UStaticMesh* FloorMesh = Make<UStaticMesh>(TEXT("/DFSim/SampleMod/Meshes/SM_Floor"), TEXT("SM_Floor"));
	if (!DFSimBaseMeshes::SetUpFloorMesh(*FloorMesh, Material))
	{
		UE_LOG(LogDFSimSampleMod, Error, TEXT("The floor's mesh could not be made"));
		return 1;
	}
	Floor->Mesh = FloorMesh;
	Floor->Material = Material;

	// Two inclines: a belt that climbs a level in two cells and one that comes down. Each is a box two cells long and two levels tall that takes items in on the west
	// face and hands them on from the east face, a level up or down, so a belt carries on at the level it lands on, held by its links to the incline.
	UStaticMesh* InclineMeshes[2] = {};
	UDFSimStructureDef* Inclines[2] = {};
	for (int32 Descending = 0; Descending < 2; ++Descending)
	{
		const TCHAR* Name = Descending == 0 ? TEXT("Incline") : TEXT("Decline");
		UDFSimStructureDef* Incline = Make<UDFSimStructureDef>(*FString::Printf(TEXT("/DFSim/SampleMod/Structures/DA_%s"), Name), *FString::Printf(TEXT("DA_%s"), Name));
		Incline->DisplayName = FText::FromString(Name);
		Incline->bRequiresOre = false;
		Incline->Width = 2;
		Incline->Depth = 1;
		Incline->Height = 2;
		Incline->bHanging = true;
		Incline->Machine.InputSlots = 1;
		Incline->Machine.InputLimit = 1;
		Incline->Machine.HandOnInterval = 4;
		FDFSimPort& Entry = Incline->Ports.AddDefaulted_GetRef();
		Entry.X = 0;
		Entry.Y = 0;
		Entry.Level = Descending == 0 ? 0 : 1;
		Entry.Direction = EDFSimPortDirection::West;
		Entry.bOutput = false;
		FDFSimPort& Exit = Incline->Ports.AddDefaulted_GetRef();
		Exit.X = 1;
		Exit.Y = 0;
		Exit.Level = Descending == 0 ? 1 : 0;
		Exit.Direction = EDFSimPortDirection::East;
		Exit.bOutput = true;
		InclineMeshes[Descending] = Make<UStaticMesh>(*FString::Printf(TEXT("/DFSim/SampleMod/Meshes/SM_%s"), Name), *FString::Printf(TEXT("SM_%s"), Name));
		if (!DFSimBaseMeshes::SetUpInclineMesh(*InclineMeshes[Descending], Material, Descending != 0))
		{
			UE_LOG(LogDFSimSampleMod, Error, TEXT("The mesh of the %s could not be made"), Name);
			return 1;
		}
		Incline->Mesh = InclineMeshes[Descending];
		Incline->Material = Material;
		Inclines[Descending] = Incline;
	}

	// The ids come from the registry of the mod, which keeps them for good
	if (!Steel->AssignId(Error) || !Foundry->AssignId(Error) || !Floor->AssignId(Error) || !Inclines[0]->AssignId(Error) || !Inclines[1]->AssignId(Error))
	{
		UE_LOG(LogDFSimSampleMod, Error, TEXT("%s"), *Error);
		return 1;
	}
	Pack->Items.Reset();
	Pack->Items.Add(Steel);
	Pack->Structures.Reset();
	Pack->Structures.Add(Foundry);
	Pack->Structures.Add(Floor);
	Pack->Structures.Add(Inclines[0]);
	Pack->Structures.Add(Inclines[1]);

	for (UObject* Asset : TArray<UObject*>{ Steel, CastSteel, Mesh, Foundry, FloorMesh, Floor, InclineMeshes[0], Inclines[0], InclineMeshes[1], Inclines[1], Pack })
	{
		if (!Save(Asset, Error))
		{
			UE_LOG(LogDFSimSampleMod, Error, TEXT("%s"), *Error);
			return 1;
		}
	}

	// The mod must be valid, and must compile with the base game
	FDataValidationContext Context;
	if (Pack->IsDataValid(Context) == EDataValidationResult::Invalid)
	{
		for (const FDataValidationContext::FIssue& Issue : Context.GetIssues())
		{
			UE_LOG(LogDFSimSampleMod, Error, TEXT("%s"), *Issue.Message.ToString());
		}
		return 1;
	}
	DFSim::FContent Content;
	const UDFSimContentPack* Both[] = { BasePack, Pack };
	if (!DFSimContent::Compile(Both, Content, Error))
	{
		UE_LOG(LogDFSimSampleMod, Error, TEXT("The mod does not compile with the base game: %s"), *Error);
		return 1;
	}
	UE_LOG(LogDFSimSampleMod, Display, TEXT("Made the sample mod, pack %016llx: with the base game %d structures and %d items, hash %016llx"), Pack->PackId, Content.Num(), Content.NumItems(),
		Content.Hash());
	return 0;
}
