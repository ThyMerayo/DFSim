// Copyright Diego Merayo Merayo. All Rights Reserved

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#include "DFSimArtPackage.h"
#include "DFSimContentAssets.h"
#include "DFSimContentCompiler.h"
#include "DFSimContentRegistry.h"
#include "DFSimContentSession.h"
#include "DFSimContentSummary.h"
#include "DFSimHostScreen.h"
#include "DFSimModBundle.h"
#include "DFSimSessionParams.h"
#include "Factory/FactorySimulation.h"
#include "Lockstep/Simulation.h"
#include "Replay/Replay.h"
#include "Snapshot/Snapshot.h"

#if WITH_DEV_AUTOMATION_TESTS

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#endif

#define DFSIM_CONTENT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentBaseTest, "DFSim.FactoryRuntime.Content.Base", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentCompileTest, "DFSim.FactoryRuntime.Content.Compile", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentSampleModTest, "DFSim.FactoryRuntime.Content.SampleMod", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentSessionTest, "DFSim.FactoryRuntime.Content.Session", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentSavesTest, "DFSim.FactoryRuntime.Content.Saves", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentArtTest, "DFSim.FactoryRuntime.Content.Art", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentHostModelTest, "DFSim.FactoryRuntime.Content.HostModel", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentFetchTest, "DFSim.FactoryRuntime.Content.Fetch", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentBoxesTest, "DFSim.FactoryRuntime.Content.Boxes", DFSIM_CONTENT_TEST_FLAGS)
#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentRegistryTest, "DFSim.FactoryRuntime.Content.Registry", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentStacksTest, "DFSim.FactoryRuntime.Content.Stacks", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentUnusedTest, "DFSim.FactoryRuntime.Content.Unused", DFSIM_CONTENT_TEST_FLAGS)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDFSimContentDuplicateTest, "DFSim.FactoryRuntime.Content.Duplicate", DFSIM_CONTENT_TEST_FLAGS)
#endif

namespace
{
	// Assets that are not saved anywhere, kept alive until the maker goes
	struct FAssetMaker
	{
		TArray<TStrongObjectPtr<UObject>> Keep;

		template <typename T> T* Make()
		{
			T* Asset = NewObject<T>(GetTransientPackage());
			Keep.Add(TStrongObjectPtr<UObject>(Asset));
			return Asset;
		}

		UDFSimItemDef* Item(int32 Id, int32 StackSize = 100)
		{
			UDFSimItemDef* Asset = Make<UDFSimItemDef>();
			Asset->Id = Id;
			Asset->StackSize = StackSize;
			return Asset;
		}

		UDFSimRecipeDef* Recipe(int32 Ticks, UDFSimItemDef* In, int32 InAmount, UDFSimItemDef* Out, int32 OutAmount)
		{
			UDFSimRecipeDef* Asset = Make<UDFSimRecipeDef>();
			Asset->Ticks = Ticks;
			if (In != nullptr)
			{
				FDFSimRecipeLine& Line = Asset->Inputs.AddDefaulted_GetRef();
				Line.Item = In;
				Line.Amount = InAmount;
			}
			FDFSimRecipeLine& Line = Asset->Outputs.AddDefaulted_GetRef();
			Line.Item = Out;
			Line.Amount = OutAmount;
			return Asset;
		}

		UDFSimStructureDef* Structure(int32 Id, UDFSimRecipeDef* Recipe, int32 InputSlots = 1, int32 HandOn = 4)
		{
			UDFSimStructureDef* Asset = Make<UDFSimStructureDef>();
			Asset->Id = Id;
			Asset->Machine.Recipe = Recipe;
			Asset->Machine.InputSlots = InputSlots;
			Asset->Machine.HandOnInterval = HandOn;
			return Asset;
		}

		UDFSimContentPack* Pack(const TArray<UDFSimItemDef*>& Items, const TArray<UDFSimStructureDef*>& Structures)
		{
			UDFSimContentPack* Asset = Make<UDFSimContentPack>();
			for (UDFSimItemDef* Item : Items)
			{
				Asset->Items.Add(Item);
			}
			for (UDFSimStructureDef* Structure : Structures)
			{
				Asset->Structures.Add(Structure);
			}
			return Asset;
		}
	};
} // namespace

bool FDFSimContentBaseTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	// The base game's assets compile to the very table the built-in base content is, so the two cannot drift apart
	const UDFSimContentPack* Pack = LoadObject<UDFSimContentPack>(nullptr, DFSimContent::BasePackPath);
	TestNotNull(TEXT("The base pack loads"), Pack);
	if (Pack == nullptr)
	{
		return false;
	}
	FContent Compiled;
	FString Error;
	TestTrue(*FString::Printf(TEXT("The base pack compiles (%s)"), *Error), DFSimContent::Compile(*Pack, Compiled, Error));
	const FContent Built = FContent::MakeBase();
	TestTrue(TEXT("It is valid"), Compiled.Validate() == EContentError::None);
	TestEqual(TEXT("Five kinds"), Compiled.Num(), Built.Num());
	TestEqual(TEXT("Three items"), Compiled.NumItems(), Built.NumItems());
	TestEqual(TEXT("The same hash as the built-in content"), Compiled.Hash(), Built.Hash());
	TestEqual(TEXT("And that is what the game uses"), DFSimContent::GetBaseContent().Hash(), Built.Hash());

	// The kinds are where the names of the base content say they are
	for (int32 Index = 0; Index < Built.Num(); ++Index)
	{
		TestEqual(*FString::Printf(TEXT("Kind %d has the same id"), Index + 1), static_cast<int32>(Compiled.GetDef(static_cast<uint32>(Index) + 1).Id),
			static_cast<int32>(Built.GetDef(static_cast<uint32>(Index) + 1).Id));
	}

	// Each structure has a mesh made to the size of a tile (inside it, on the ground) and the material that shows its colors, and its top is where the view puts the
	// arrow and the items: the belt is low and the furnace's chimney is the highest
	{
		const float Tops[] = { 10.0f, 76.0f, 85.0f, 44.0f, 70.0f };
		for (int32 Index = 0; Index < Pack->Structures.Num(); ++Index)
		{
			const UDFSimStructureDef* Structure = Pack->Structures[Index];
			const UStaticMesh* Mesh = Structure != nullptr ? Structure->Mesh.LoadSynchronous() : nullptr;
			TestNotNull(*FString::Printf(TEXT("Structure %d has a mesh"), Index + 1), Mesh);
			if (Mesh == nullptr)
			{
				continue;
			}
			const FBoxSphereBounds Bounds = Mesh->GetBounds();
			TestTrue(*FString::Printf(TEXT("Mesh %d is inside its tile"), Index + 1), Bounds.BoxExtent.X <= 50.01 && Bounds.BoxExtent.Y <= 50.01);
			TestTrue(*FString::Printf(TEXT("Mesh %d stands on the ground"), Index + 1), FMath::IsNearlyEqual(static_cast<float>(Bounds.Origin.Z - Bounds.BoxExtent.Z), 0.0f, 0.01f));
			TestTrue(*FString::Printf(TEXT("Mesh %d is as high as it was made"), Index + 1), FMath::IsNearlyEqual(static_cast<float>(Bounds.Origin.Z + Bounds.BoxExtent.Z), Tops[Index], 0.01f));
			TestNotNull(*FString::Printf(TEXT("Structure %d has the material"), Index + 1), Structure->Material.LoadSynchronous());
		}
	}

	// And a game on it plays the same as one on the built-in content
	FFactorySimulation FromAssets(7, Compiled);
	FFactorySimulation FromCode(7, Built);
	TestEqual(TEXT("A world made from them has the same hash"), FromAssets.Hash(), FromCode.Hash());
	return true;
}

bool FDFSimContentSampleModTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	// The sample mod is a folder of the plugin with a pack of its own, which is loaded by path like the base game's
	const UDFSimContentPack* Mod = LoadObject<UDFSimContentPack>(nullptr, TEXT("/DFSim/SampleMod/DA_SampleModPack.DA_SampleModPack"));
	const UDFSimContentPack* Base = LoadObject<UDFSimContentPack>(nullptr, DFSimContent::BasePackPath);
	TestNotNull(TEXT("The sample mod's pack loads: its folder is in the plugin"), Mod);
	TestNotNull(TEXT("The base pack loads"), Base);
	if (Mod == nullptr || Base == nullptr)
	{
		return false;
	}
	TestTrue(TEXT("It has a pack id of its own"), Mod->PackId != 0);
	TestEqual(TEXT("One item and four structures"), Mod->Items.Num() + Mod->Structures.Num() * 10, 41);
	if (Mod->Structures.Num() == 4 && Mod->Structures[0] != nullptr && Mod->Structures[1] != nullptr && Mod->Structures[2] != nullptr && Mod->Structures[3] != nullptr)
	{
		// The inclines: two cells long and two levels tall, that hang, with a port in on the west and a port out on the east a level up or down
		for (int32 Index = 2; Index < 4; ++Index)
		{
			const UDFSimStructureDef& Slope = *Mod->Structures[Index];
			const bool bUp = Index == 2;
			TestTrue(TEXT("An incline is two cells long, one wide and two levels tall, and hangs"), Slope.bHanging && !Slope.bSurface && Slope.Width == 2 && Slope.Depth == 1 && Slope.Height == 2);
			TestTrue(TEXT("It takes items in at the west end and hands them on at the east end, a level up or down"), Slope.Ports.Num() == 2 && !Slope.Ports[0].bOutput && Slope.Ports[0].X == 0 && Slope.Ports[0].Direction == EDFSimPortDirection::West && Slope.Ports[0].Level == (bUp ? 0 : 1) && Slope.Ports[1].bOutput && Slope.Ports[1].X == 1 && Slope.Ports[1].Direction == EDFSimPortDirection::East && Slope.Ports[1].Level == (bUp ? 1 : 0));
			TestNotNull(TEXT("With a mesh of its own"), Slope.Mesh.LoadSynchronous());
		}
		TestFalse(TEXT("The foundry and the floor do not hang"), Mod->Structures[0]->bHanging || Mod->Structures[1]->bHanging);
		TestTrue(TEXT("The second is a floor: three by three, a level tall, with a surface, and a mesh of its own"), Mod->Structures[1]->bSurface && Mod->Structures[1]->Width == 3 && Mod->Structures[1]->Depth == 3 && Mod->Structures[1]->Height == 1 && Mod->Structures[1]->Mesh.LoadSynchronous() != nullptr);
		TestFalse(TEXT("And the foundry has none"), Mod->Structures[0]->bSurface);
		// The art of the mod's own: the view finds it by the kind's pack and id
		TestNotNull(TEXT("The foundry has a mesh"), Mod->Structures[0]->Mesh.LoadSynchronous());
		TestNotNull(TEXT("And a material"), Mod->Structures[0]->Material.LoadSynchronous());
	}

#if WITH_EDITOR
	{
		FDataValidationContext Context;
		TestTrue(TEXT("The pack is valid, though its recipe takes the base game's plate: a mod is checked with the base game"), Mod->IsDataValid(Context) == EDataValidationResult::Valid);
		FDFSimRegistry Registry;
		FString Error;
		FString Path;
		TestTrue(TEXT("It has a registry"), FDFSimRegistry::FindFor(*Mod, Path) && Registry.Load(Path, Error));
		TestEqual(TEXT("Of its pack id"), Registry.Pack, Mod->PackId);
		TestEqual(TEXT("With its item and its two structures"), Registry.Items.Num() + Registry.Structures.Num(), 5);
	}
#endif

	// Compiled with the base game, its kinds come after the base game's, and it is not the base game alone
	FContent Content;
	FString Error;
	const UDFSimContentPack* Both[] = { Mod, Base };
	TestTrue(*FString::Printf(TEXT("It compiles with the base game (%s)"), *Error), DFSimContent::Compile(Both, Content, Error));
	TestEqual(TEXT("Nine kinds"), Content.Num(), 9);
	TestEqual(TEXT("Four items"), Content.NumItems(), 4);
	TestEqual(TEXT("The foundry is the first of the mod's kinds, in the mod's pack"), Content.GetDef(6).Pack, Mod->PackId);
	TestTrue(TEXT("The floor is the next, and the only kind with a surface"), Content.GetDef(7).Pack == Mod->PackId && Content.GetDef(7).bSurface && !Content.GetDef(6).bSurface && !Content.GetDef(4).bSurface);
	TestTrue(TEXT("The inclines are the last two, and hang, as the base game's belt does"), Content.GetDef(8).bHanging && Content.GetDef(9).bHanging && Content.GetDef(1).bHanging && !Content.GetDef(7).bHanging && !Content.GetDef(6).bHanging);
	TestEqual(TEXT("Steel is the last item"), Content.GetItem(4).Pack, Mod->PackId);
	TestTrue(TEXT("The table is not the base game's"), Content.Hash() != FContent::MakeBase().Hash());
	const UDFSimContentPack* Alone[] = { Mod };
	FContent NotEnough;
	TestFalse(TEXT("Without the base game it has no plate to cast"), DFSimContent::Compile(Alone, NotEnough, Error));

	// And it plays: plates on a belt into the foundry make steel, which it hands on to a chest
	FFactorySimulation Sim(3, Content);
	const auto Place = [](int32 X, int32 Kind, int32 Direction) {
		FCommand Command;
		Command.Type = static_cast<uint16>(EFactoryCommand::Place);
		Command.Args[0] = X;
		Command.Args[1] = 10;
		Command.Args[2] = Kind;
		Command.Args[3] = Direction;
		return Command;
	};
	const int32 East = static_cast<int32>(EDirection::East);
	const FCommand Builds[] = { Place(10, 1, East), Place(11, 6, East), Place(12, 4, East) };
	Sim.Step(Builds, UE_ARRAY_COUNT(Builds));
	TestEqual(TEXT("The three are placed"), Sim.CountBuildings(), 3);
	int32 Fed = 0;
	for (int32 Tick = 0; Tick < 200; ++Tick)
	{
		if (Fed < 2 && Sim.Inject(10, 10, 2))
		{
			++Fed;
		}
		Sim.Step(nullptr, 0);
	}
	TestEqual(TEXT("Two plates were fed"), Fed, 2);
	TestEqual(TEXT("One steel came out and is in the chest"), static_cast<int32>(Sim.GetStored(12, 10, 4)), 1);
	TestEqual(TEXT("The plates are used up"), static_cast<int32>(Sim.GetStored(12, 10, 2)), 0);

	// The floor takes what is built on it: a chest a level up, and the floor stays while it is there
	const auto PlaceAt = [](int32 X, int32 Y, int32 Kind, int32 Level) {
		FCommand Command;
		Command.Type = static_cast<uint16>(EFactoryCommand::Place);
		Command.Args[0] = X;
		Command.Args[1] = Y;
		Command.Args[2] = Kind;
		Command.Args[3] = static_cast<int32>(EDirection::East) + 256 * Level;
		return Command;
	};
	TestTrue(TEXT("A floor is built on the ground"), Sim.Apply(PlaceAt(20, 20, 7, 0)) == EFactoryResult::Done);
	TestTrue(TEXT("A chest on it"), Sim.Apply(PlaceAt(21, 21, 4, 1)) == EFactoryResult::Done);
	TestTrue(TEXT("Nothing can be built a level up where there is no floor"), Sim.Apply(PlaceAt(25, 25, 4, 1)) != EFactoryResult::Done);
	FCommand TakeDown;
	TakeDown.Type = static_cast<uint16>(EFactoryCommand::Remove);
	TakeDown.Args[0] = 20;
	TakeDown.Args[1] = 20;
	TakeDown.Args[2] = 0;
	TestTrue(TEXT("The floor is not taken down with the chest on it"), Sim.Apply(TakeDown) != EFactoryResult::Done);
	return true;
}

bool FDFSimContentSessionTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	const UDFSimContentPack* Mod = LoadObject<UDFSimContentPack>(nullptr, TEXT("/DFSim/SampleMod/DA_SampleModPack.DA_SampleModPack"));
	TestNotNull(TEXT("The sample mod's pack loads"), Mod);
	if (Mod == nullptr)
	{
		return false;
	}
	const uint64 ModId = Mod->PackId;
	FString Error;

	// A pack id is written as 16 hex digits and read back
	{
		uint64 Back = 0;
		TestEqual(TEXT("Written as 16 digits"), DFSimContent::PackIdToString(0xabcdef0123456789ull), FString(TEXT("abcdef0123456789")));
		TestTrue(TEXT("Read back"), DFSimContent::ParsePackId(TEXT("abcdef0123456789"), Back) && Back == 0xabcdef0123456789ull);
		TestFalse(TEXT("Too short is refused"), DFSimContent::ParsePackId(TEXT("abcdef"), Back));
		TestFalse(TEXT("Not hex is refused"), DFSimContent::ParsePackId(TEXT("abcdef012345678g"), Back));
		TArray<uint64> List;
		TestTrue(TEXT("A list of two"), DFSimContent::ParsePackIds(TEXT("0000000000000001, 0000000000000002"), List, Error) && List.Num() == 2 && List[1] == 2);
		TestFalse(TEXT("A list with a bad one is refused"), DFSimContent::ParsePackIds(TEXT("0000000000000001,nope"), List, Error));
		TestEqual(TEXT("And leaves nothing"), List.Num(), 0);
	}

	// A mod is found by its pack id, from the asset registry, and not otherwise
	{
		const UDFSimContentPack* Found = DFSimContent::FindModPack(ModId);
		TestTrue(TEXT("The sample mod is found by its pack id"), Found == Mod);
		TestNull(TEXT("An id nobody has is not"), DFSimContent::FindModPack(0x1234567812345678ull));
	}

	// The content of the base game and a mod, and what is refused
	{
		FContent Content;
		const uint64 Mods[] = { ModId };
		TestTrue(*FString::Printf(TEXT("The base game and the sample mod (%s)"), *Error), DFSimContent::BuildContent(Mods, Content, Error));
		TestEqual(TEXT("Nine kinds"), Content.Num(), 9);
		TestTrue(TEXT("With no mods it is the base game's"), DFSimContent::BuildContent({}, Content, Error) && Content.Hash() == FContent::MakeBase().Hash());

		const uint64 Missing[] = { ModId, 0x1234567812345678ull, 0x1111111111111111ull };
		TestFalse(TEXT("A mod that is not there is refused"), DFSimContent::BuildContent(Missing, Content, Error));
		TestTrue(TEXT("Naming each one that is missing"), Error.Contains(TEXT("1234567812345678")) && Error.Contains(TEXT("1111111111111111")) && !Error.Contains(DFSimContent::PackIdToString(ModId)));
		const uint64 Base[] = { 0 };
		TestFalse(TEXT("The base game's pack id is not a mod"), DFSimContent::BuildContent(Base, Content, Error));
		const uint64 Twice[] = { ModId, ModId };
		TestFalse(TEXT("A mod twice is refused"), DFSimContent::BuildContent(Twice, Content, Error));
	}

	// The host puts the mods and the hash in the parameters, and a peer builds the same table from them
	{
		FDFSimSessionParams Params;
		const uint64 Mods[] = { ModId };
		TestTrue(*FString::Printf(TEXT("The host sets the session up (%s)"), *Error), DFSimContent::SetUpSession(Params, Mods, Error));
		TestEqual(TEXT("With the mod"), Params.ContentPacks.Num(), 1);
		TestEqual(TEXT("Which is the pack id, bit for bit"), static_cast<uint64>(Params.ContentPacks[0]), ModId);
		FContent HostContent;
		TestTrue(TEXT("The host's table"), DFSimContent::BuildContent(Mods, HostContent, Error));
		TestEqual(TEXT("And its hash is in the parameters"), static_cast<uint64>(Params.ContentHash), HostContent.Hash());

		FContent PeerContent;
		TestTrue(*FString::Printf(TEXT("A peer with the mod builds from them (%s)"), *Error), DFSimContent::BuildSessionContent(Params, PeerContent, Error));
		TestEqual(TEXT("The same table"), PeerContent.Hash(), HostContent.Hash());
		TestTrue(TEXT("A simulation from them has the mod's kinds"), DFSimContent::MakeSessionSimulation(Params).IsValid());

		FDFSimSessionParams WrongHash = Params;
		WrongHash.ContentHash ^= 1;
		TestFalse(TEXT("Another table than the host's is refused"), DFSimContent::BuildSessionContent(WrongHash, PeerContent, Error));
		TestTrue(TEXT("Saying so"), Error.Contains(TEXT("not the host's")));
		AddExpectedError(TEXT("Cannot play this game"), EAutomationExpectedErrorFlags::Contains, 1);
		TestFalse(TEXT("And no simulation is made"), DFSimContent::MakeSessionSimulation(WrongHash).IsValid());

		FDFSimSessionParams Lacking = Params;
		Lacking.ContentPacks[0] = 0x1234567812345678ll;
		TestFalse(TEXT("A peer without the mod cannot build the game"), DFSimContent::BuildSessionContent(Lacking, PeerContent, Error));
		TestTrue(TEXT("Saying which"), Error.Contains(TEXT("1234567812345678")));

		FDFSimSessionParams Plain;
		TestTrue(TEXT("A game with no mods is the base game's"), DFSimContent::MakeSessionSimulation(Plain).IsValid());
		TestTrue(TEXT("The host of one sets the hash too"), DFSimContent::SetUpSession(Plain, {}, Error) && static_cast<uint64>(Plain.ContentHash) == FContent::MakeBase().Hash());
		TestTrue(TEXT("And a peer builds it"), DFSimContent::BuildSessionContent(Plain, PeerContent, Error));
	}
	return true;
}

bool FDFSimContentFetchTest::RunTest(const FString& Parameters)
{
	const UDFSimContentPack* Mod = LoadObject<UDFSimContentPack>(nullptr, TEXT("/DFSim/SampleMod/DA_SampleModPack.DA_SampleModPack"));
	TestNotNull(TEXT("The sample mod's pack loads"), Mod);
	if (Mod == nullptr)
	{
		return false;
	}
	const uint64 PackId = Mod->PackId;
	const TArray<uint64> Mods = { PackId };

	// The host: its game with the mod, and the mod as bytes
	FDFSimSessionParams Params;
	FString Error;
	TestTrue(*FString::Printf(TEXT("The host sets the game up (%s)"), *Error), DFSimContent::SetUpSession(Params, Mods, Error));
	TArray<uint8> Bytes;
	TestTrue(*FString::Printf(TEXT("The mod makes a bundle (%s)"), *Error), DFSimContent::WriteModBundle(*Mod, Bytes, Error));
	TestTrue(TEXT("It is small"), Bytes.Num() > 0 && Bytes.Num() < 4096);

	// The peer does not have the mod
	DFSimContent::SetModHidden(PackId, true);
	DFSimContent::ForgetFetchedMods();
	ON_SCOPE_EXIT
	{
		DFSimContent::SetModHidden(PackId, false);
		DFSimContent::ForgetFetchedMods();
	};
	TestNull(TEXT("It cannot find the pack"), DFSimContent::FindModPack(PackId));
	TArray<DFSimContent::FModInfo> Listed;
	DFSimContent::ListModPacks(Listed);
	TestFalse(TEXT("And does not list it"), Listed.ContainsByPredicate([PackId](const DFSimContent::FModInfo& Info) { return Info.PackId == PackId; }));
	DFSim::FContent Content;
	TestFalse(TEXT("It cannot build the game"), DFSimContent::BuildSessionContent(Params, Content, Error));
	TestTrue(TEXT("The reason names the mod"), Error.Contains(DFSimContent::PackIdToString(PackId)));

	// Bytes that are not the bundle of that pack are refused, and nothing is kept
	TArray<uint8> Cut = Bytes;
	Cut.SetNum(Cut.Num() - 3);
	TArray<uint8> Long = Bytes;
	Long.Add(0);
	TArray<uint8> BadMagic = Bytes;
	BadMagic[0] ^= 0x01;
	TArray<uint8> TooMany = Bytes;
	TooMany[16] = 0xff; // the count of items is at bytes 13 to 16
	TestFalse(TEXT("Cut short"), DFSimContent::StoreFetchedMod(PackId, Cut, Error));
	TestFalse(TEXT("With bytes after its end"), DFSimContent::StoreFetchedMod(PackId, Long, Error));
	TestFalse(TEXT("Not a bundle"), DFSimContent::StoreFetchedMod(PackId, BadMagic, Error));
	TestFalse(TEXT("A count that is a lie"), DFSimContent::StoreFetchedMod(PackId, TooMany, Error));
	TestFalse(TEXT("Of another pack than the one asked for"), DFSimContent::StoreFetchedMod(PackId ^ 1, Bytes, Error));
	TestFalse(TEXT("Of no pack"), DFSimContent::StoreFetchedMod(0, Bytes, Error));
	TestFalse(TEXT("Nothing at all"), DFSimContent::StoreFetchedMod(PackId, TConstArrayView<uint8>(), Error));
	TestNull(TEXT("Nothing was kept"), DFSimContent::FindModPack(PackId));

	// Numbers out of bounds are the compiler's to refuse, as for an installed pack: a stack of no size
	TArray<uint8> NoStack = Bytes;
	for (int32 Byte = 21; Byte < 25; ++Byte) // the first item: its id at 17 to 20, its stack size at 21 to 24
	{
		NoStack[Byte] = 0;
	}
	TestTrue(TEXT("It is stored"), DFSimContent::StoreFetchedMod(PackId, NoStack, Error));
	TestFalse(TEXT("But the game cannot be built from it"), DFSimContent::BuildContent(Mods, Content, Error));
	TestFalse(TEXT("The reason is given"), Error.IsEmpty());

	// The real bundle: the peer has the pack, and the table is the host's
	TestTrue(*FString::Printf(TEXT("The bundle is accepted (%s)"), *Error), DFSimContent::StoreFetchedMod(PackId, Bytes, Error));
	const UDFSimContentPack* Fetched = DFSimContent::FindModPack(PackId);
	TestNotNull(TEXT("The peer finds the pack"), Fetched);
	TestTrue(TEXT("It is not the installed one"), Fetched != Mod);
	TestTrue(*FString::Printf(TEXT("The peer builds the host's table (%s)"), *Error), DFSimContent::BuildSessionContent(Params, Content, Error));
	TestEqual(TEXT("With the host's hash"), Content.Hash(), static_cast<uint64>(Params.ContentHash));
	TestEqual(TEXT("And the mod's kinds"), Content.Num(), 9);
	TestTrue(TEXT("A simulation can be made"), DFSimContent::MakeSessionSimulation(Params).IsValid());

	// Fetched, the pack can be sent on
	TArray<uint8> Again;
	TestTrue(TEXT("A fetched pack makes a bundle"), Fetched != nullptr && DFSimContent::WriteModBundle(*Fetched, Again, Error));
	// A peer that has no art package has no art to name or to give: what it sends on has the data and not the art, and makes the same table
	DFSimContent::ForgetFetchedMods();
	TestTrue(TEXT("A peer takes it"), DFSimContent::StoreFetchedMod(PackId, Again, Error));
	TestTrue(TEXT("And builds the host's table"), DFSimContent::BuildSessionContent(Params, Content, Error) && Content.Hash() == static_cast<uint64>(Params.ContentHash));
	return true;
}

namespace
{
	FDFSimPort MakeAssetPort(int32 X, int32 Y, EDFSimPortDirection Direction, bool bOutput)
	{
		FDFSimPort Port;
		Port.X = X;
		Port.Y = Y;
		Port.Direction = Direction;
		Port.bOutput = bOutput;
		return Port;
	}
} // namespace

bool FDFSimContentBoxesTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	// A 3 x 2 x 2 structure that takes in at its west end and hands on at its east end, next to a plain one
	FAssetMaker Maker;
	UDFSimStructureDef* Big = Maker.Structure(1, nullptr);
	Big->Width = 3;
	Big->Depth = 2;
	Big->Height = 2;
	Big->bSurface = true;
	Big->Ports.Add(MakeAssetPort(0, 0, EDFSimPortDirection::West, false));
	Big->Ports.Add(MakeAssetPort(2, 1, EDFSimPortDirection::East, true));
	UDFSimStructureDef* Plain = Maker.Structure(2, nullptr);
	UDFSimContentPack* Pack = Maker.Pack({}, { Big, Plain });
	Pack->PackId = 0x0badc0de12345678ull;
	Plain->bHanging = true;

	// The assets compile to the box and the ports of the table
	FContent Content;
	FString Error;
	TestTrue(*FString::Printf(TEXT("The pack compiles (%s)"), *Error), DFSimContent::Compile(*Pack, Content, Error));
	const FStructureDef& Compiled = Content.GetDef(1);
	TestTrue(TEXT("It has the box"), Compiled.Width == 3 && Compiled.Depth == 2 && Compiled.Height == 2);
	TestTrue(TEXT("And a surface, which the plain one lacks"), Compiled.bSurface && !Content.GetDef(2).bSurface);
	TestTrue(TEXT("The plain one may hang, which the big one may not"), Content.GetDef(2).bHanging && !Compiled.bHanging);
	TestEqual(TEXT("And two ports"), static_cast<int32>(Compiled.NumPorts), 2);
	TestTrue(TEXT("The first takes in at the west"), !Compiled.Ports[0].bOutput && Compiled.Ports[0].X == 0 && Compiled.Ports[0].Y == 0 && Compiled.Ports[0].Direction == 2);
	TestTrue(TEXT("The second hands on at the east"), Compiled.Ports[1].bOutput && Compiled.Ports[1].X == 2 && Compiled.Ports[1].Y == 1 && Compiled.Ports[1].Direction == 0);
	TestTrue(TEXT("The plain one is one cell with no ports"), Content.GetDef(2).Width == 1 && Content.GetDef(2).Depth == 1 && Content.GetDef(2).Height == 1 && Content.GetDef(2).NumPorts == 0);

	// The box and the ports are in the hash, so a host and a peer that disagree on them do not play together
	FContent Smaller;
	Big->Width = 2;
	Big->Ports[1].X = 1;
	TestTrue(TEXT("A smaller box compiles"), DFSimContent::Compile(*Pack, Smaller, Error));
	TestTrue(TEXT("And is another table"), Smaller.Hash() != Content.Hash());
	Big->Width = 3;
	Big->Ports[1].X = 2;
	FContent NoSurface;
	Big->bSurface = false;
	TestTrue(TEXT("The same without a surface compiles"), DFSimContent::Compile(*Pack, NoSurface, Error));
	TestTrue(TEXT("And is another table: whether others can stand on it is in the hash"), NoSurface.Hash() != Content.Hash());
	Big->bSurface = true;
	FContent NoHanging;
	Plain->bHanging = false;
	TestTrue(TEXT("The same with nothing that hangs compiles"), DFSimContent::Compile(*Pack, NoHanging, Error));
	TestTrue(TEXT("And is another table: whether a kind is held by its links is in the hash"), NoHanging.Hash() != Content.Hash());
	Plain->bHanging = true;

	// What the bundle carries: the peer makes the same table from the bytes
	TArray<uint8> Bytes;
	TestTrue(*FString::Printf(TEXT("The bundle is made (%s)"), *Error), DFSimContent::WriteModBundle(*Pack, Bytes, Error));
	DFSimContent::ForgetFetchedMods();
	ON_SCOPE_EXIT
	{
		DFSimContent::ForgetFetchedMods();
	};
	TestTrue(*FString::Printf(TEXT("The peer takes it (%s)"), *Error), DFSimContent::StoreFetchedMod(Pack->PackId, Bytes, Error));
	const UDFSimContentPack* Fetched = DFSimContent::FindFetchedMod(Pack->PackId);
	TestNotNull(TEXT("And has the pack"), Fetched);
	if (Fetched != nullptr)
	{
		FContent Peer;
		TestTrue(*FString::Printf(TEXT("It compiles (%s)"), *Error), DFSimContent::Compile(*Fetched, Peer, Error));
		TestEqual(TEXT("To the host's table"), Peer.Hash(), Content.Hash());
		TestTrue(TEXT("With its surface"), Peer.GetDef(1).bSurface && !Peer.GetDef(2).bSurface);
		TestTrue(TEXT("And what hangs"), Peer.GetDef(2).bHanging && !Peer.GetDef(1).bHanging);
	}

	// What is refused: a box that is not one, too many ports, a port off its face, two that hand on
	const auto Refused = [&](const TCHAR* What) {
		FContent Out;
		FString Reason;
		TestFalse(What, DFSimContent::Compile(*Pack, Out, Reason));
		TestFalse(TEXT("With the reason"), Reason.IsEmpty());
	};
	Big->bHanging = true;
	Refused(TEXT("A kind that hangs and is a surface"));
	Big->bHanging = false;
	Big->Width = 0;
	Refused(TEXT("A box of no width"));
	Big->Width = DFSim::CellsPerChunk + 1;
	Refused(TEXT("A box wider than a chunk"));
	Big->Width = 3;
	Big->Height = DFSim::MaxBoxHeight + 1;
	Refused(TEXT("A box taller than the limit"));
	Big->Height = 2;
	Big->Ports[0].X = 1;
	Refused(TEXT("A port off its face"));
	Big->Ports[0].X = 0;
	Big->Ports[0].bOutput = true;
	Refused(TEXT("Two ports that hand on"));
	Big->Ports[0].bOutput = false;
	while (Big->Ports.Num() <= DFSim::MaxPorts)
	{
		Big->Ports.Add(MakeAssetPort(0, 0, EDFSimPortDirection::West, false));
	}
	Refused(TEXT("More ports than there may be"));
	Big->Ports.SetNum(2);
	FContent Again;
	TestTrue(TEXT("Put right it compiles again"), DFSimContent::Compile(*Pack, Again, Error) && Again.Hash() == Content.Hash());
	return true;
}

namespace
{
	// A pak of the given files, as the script of the package does: each is a file on disk and its path in the pak, from the content of the plugin. False without
	// UnrealPak (it is next to the editor)
	bool MakePak(const FString& PakPath, const TArray<TPair<FString, FString>>& Files)
	{
		const FString UnrealPak = FPaths::ConvertRelativePathToFull(FPaths::EngineDir() / TEXT("Binaries/Win64/UnrealPak.exe"));
		if (!IFileManager::Get().FileExists(*UnrealPak))
		{
			return false;
		}
		FString Response;
		for (const TPair<FString, FString>& File : Files)
		{
			Response += FString::Printf(TEXT("\"%s\" \"%s\"\n"), *File.Key, *File.Value);
		}
		const FString ResponsePath = PakPath + TEXT(".txt");
		IFileManager::Get().Delete(*PakPath);
		int32 Code = -1;
		FString Out, Err;
		return FFileHelper::SaveStringToFile(Response, *ResponsePath)
			&& FPlatformProcess::ExecProcess(*UnrealPak, *FString::Printf(TEXT("\"%s\" -Create=\"%s\""), *PakPath, *ResponsePath), &Code, &Out, &Err) && Code == 0
			&& IFileManager::Get().FileExists(*PakPath);
	}

	bool PackFiles(const FString& PakPath, const TArray<TPair<FString, FString>>& Files, FString& OutError)
	{
		return MakePak(PakPath, Files) && DFSimContent::InstallArtPackage(PakPath, OutError);
	}
} // namespace

bool FDFSimContentArtTest::RunTest(const FString& Parameters)
{
	const UDFSimContentPack* Mod = LoadObject<UDFSimContentPack>(nullptr, TEXT("/DFSim/SampleMod/DA_SampleModPack.DA_SampleModPack"));
	TestNotNull(TEXT("The sample mod's pack loads"), Mod);
	if (Mod == nullptr)
	{
		return false;
	}
	const uint64 PackId = Mod->PackId;
	// What an earlier run fetched is kept on disk by hash and would be found: the test starts with none
	IFileManager::Get().DeleteDirectory(*(FPaths::ProjectSavedDir() / TEXT("DFSimArt") / TEXT("Fetched")), false, true);
	DFSimContent::ForgetArt();
	ON_SCOPE_EXIT
	{
		DFSimContent::SetModHidden(PackId, false);
		DFSimContent::ForgetFetchedMods();
	};

	// The host has the art package of the mod (the file in the plugin's Art folder), and its bundle says which
	FString Error;
	const uint64 Hash = DFSimContent::FindArtPackage(PackId);
	TestTrue(TEXT("The sample mod has an art package"), Hash != 0);
	TArray<uint8> Pak;
	TestTrue(TEXT("The host reads it"), DFSimContent::ReadArtPackage(Hash, Pak));
	TArray<uint8> Bundle;
	TestTrue(*FString::Printf(TEXT("The bundle is made (%s)"), *Error), DFSimContent::WriteModBundle(*Mod, Bundle, Error));

	// A peer without the mod: the bundle says there is art, and the package is checked against that
	DFSimContent::SetModHidden(PackId, true);
	DFSimContent::ForgetFetchedMods();
	TestTrue(*FString::Printf(TEXT("The peer takes the bundle (%s)"), *Error), DFSimContent::StoreFetchedMod(PackId, Bundle, Error));
	TestEqual(TEXT("It expects that art"), DFSimContent::ExpectedArtOf(PackId), Hash);
	TestTrue(TEXT("And knows it by its hash"), DFSimContent::IsArtExpected(Hash));
	TestFalse(TEXT("Without it yet"), DFSimContent::HasArt(Hash));
	TArray<uint8> Wrong = Pak;
	Wrong[Wrong.Num() / 2] ^= 0x01;
	TestFalse(TEXT("Bytes that are not it are refused"), DFSimContent::StoreArtPackage(Hash, Wrong, Error));
	TestFalse(TEXT("Nor are bytes of nothing"), DFSimContent::StoreArtPackage(Hash, TConstArrayView<uint8>(), Error));
	TestFalse(TEXT("Still without it"), DFSimContent::HasArt(Hash));
	TestTrue(*FString::Printf(TEXT("The package is accepted (%s)"), *Error), DFSimContent::StoreArtPackage(Hash, Pak, Error));
	TestTrue(TEXT("And is in use"), DFSimContent::HasArt(Hash));

	// The structure of the fetched pack names the mesh, which loads (it is what is installed here, as the package holds only what is)
	const UDFSimContentPack* Fetched = DFSimContent::FindModPack(PackId);
	TestNotNull(TEXT("The peer finds the pack"), Fetched);
	const UDFSimStructureDef* Foundry = Fetched != nullptr && Fetched->Structures.Num() > 0 ? Fetched->Structures[0].Get() : nullptr;
	TestTrue(TEXT("Its structure names the mesh"), Foundry != nullptr && Foundry->Mesh.ToString().EndsWith(TEXT("SM_Foundry")));
	TestTrue(TEXT("That loads"), Foundry != nullptr && Foundry->Mesh.LoadSynchronous() != nullptr);

	// The paths a bundle may name
	TestTrue(TEXT("A path of the game"), DFSimContent::IsArtPathAllowed(TEXT("/DFSim/SampleMod/Meshes/SM_Foundry.SM_Foundry")));
	TestTrue(TEXT("A path of the engine"), DFSimContent::IsArtPathAllowed(TEXT("/Engine/BasicShapes/Cube.Cube")));
	TestFalse(TEXT("Not of a native class"), DFSimContent::IsArtPathAllowed(TEXT("/Script/Engine.StaticMesh")));
	TestFalse(TEXT("Not of another root"), DFSimContent::IsArtPathAllowed(TEXT("/Game/Anything.Anything")));
	TestFalse(TEXT("Not going up"), DFSimContent::IsArtPathAllowed(TEXT("/DFSim/../Game/Anything.Anything")));
	TestFalse(TEXT("Not with odd characters"), DFSimContent::IsArtPathAllowed(TEXT("/DFSim/A B.A B")));

#if WITH_EDITOR
	// Packages that are mounted, with what a package may not do. They are made with the editor's UnrealPak, and what they hold is copies of the sample's assets
	// under names that are not installed
	const FString Content = FPackageName::LongPackageNameToFilename(TEXT("/DFSim/"));
	const FString Meshes = Content / TEXT("SampleMod/Meshes");
	const FString Source = Meshes / TEXT("SM_Foundry.uasset");
	const FString Folder = FPaths::ProjectSavedDir() / TEXT("DFSimArtTest");
	IFileManager::Get().MakeDirectory(*Folder, true);
	ON_SCOPE_EXIT
	{
		DFSimContent::ForgetArt();
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
	};
	const FString Copy = Folder / TEXT("SM_ArtTestCopy.uasset");
	TestTrue(TEXT("A copy of the mesh to pack"), IFileManager::Get().Copy(*Copy, *Source) == COPY_OK);
	const FString CopyPath = Meshes / TEXT("SM_ArtTestCopy.uasset");

	// A package of files that are not installed is mounted, and what is in it is there
	const TPair<FString, FString> CopyEntry(Copy, TEXT("SampleMod/Meshes/SM_ArtTestCopy.uasset"));
	if (PackFiles(Folder / TEXT("good.pak"), { CopyEntry }, Error))
	{
		TestTrue(TEXT("Its file is there"), IFileManager::Get().FileExists(*CopyPath));
		DFSimContent::ForgetArt();
		TestFalse(TEXT("And gone when it is unmounted"), IFileManager::Get().FileExists(*CopyPath));

		// One that replaces an installed file is refused, though the rest of it is new
		const TPair<FString, FString> InstalledEntry(Source, TEXT("SampleMod/Meshes/SM_Foundry.uasset"));
		TestFalse(TEXT("A package that replaces what is installed is refused"), PackFiles(Folder / TEXT("replace.pak"), { CopyEntry, InstalledEntry }, Error));
		TestFalse(TEXT("Nothing of it is there"), IFileManager::Get().FileExists(*CopyPath));

		// One with a file that is not an asset
		const FString Ini = Folder / TEXT("Evil.ini");
		TestTrue(TEXT("A file to pack"), FFileHelper::SaveStringToFile(TEXT("[Core]"), *Ini));
		const TPair<FString, FString> IniEntry(Ini, TEXT("SampleMod/Evil.ini"));
		TestFalse(TEXT("A package with a file that is not an asset is refused"), PackFiles(Folder / TEXT("ini.pak"), { CopyEntry, IniEntry }, Error));
		TestFalse(TEXT("Nothing of it is there either"), IFileManager::Get().FileExists(*CopyPath));

		// One with an asset that is not art: a data asset of the simulation
		const FString Data = Folder / TEXT("DA_SteelCopy.uasset");
		TestTrue(TEXT("A data asset to pack"), IFileManager::Get().Copy(*Data, *(Content / TEXT("SampleMod/Items/DA_Steel.uasset"))) == COPY_OK);
		const TPair<FString, FString> DataEntry(Data, TEXT("SampleMod/Items/DA_SteelCopy.uasset"));
		TestFalse(TEXT("A package with an asset that is not art is refused"), PackFiles(Folder / TEXT("data.pak"), { DataEntry }, Error));
		TestTrue(TEXT("The reason says what it held or what it refers to"), Error.Contains(TEXT("not a kind of art")) || Error.Contains(TEXT("an art package may not")));
		TestFalse(TEXT("And it was unmounted"), IFileManager::Get().FileExists(*(Content / TEXT("SampleMod/Items/DA_SteelCopy.uasset"))));
	}
	else
	{
		AddWarning(FString::Printf(TEXT("UnrealPak is not here or the package could not be made or mounted (%s): the checks of the mounting are not run"), *Error));
	}
#endif
	return true;
}

bool FDFSimContentHostModelTest::RunTest(const FString& Parameters)
{
	const UDFSimContentPack* Mod = LoadObject<UDFSimContentPack>(nullptr, TEXT("/DFSim/SampleMod/DA_SampleModPack.DA_SampleModPack"));
	TestNotNull(TEXT("The sample mod's pack loads"), Mod);
	if (Mod == nullptr)
	{
		return false;
	}

	// The mods the registry knows are listed, the base game not among them
	TArray<DFSimContent::FModInfo> Listed;
	DFSimContent::ListModPacks(Listed);
	const DFSimContent::FModInfo* Found = Listed.FindByPredicate([&](const DFSimContent::FModInfo& Info) { return Info.PackId == Mod->PackId; });
	TestNotNull(TEXT("The sample mod is listed"), Found);
	TestEqual(TEXT("By its asset name"), Found != nullptr ? Found->Name : FString(), FString(TEXT("DA_SampleModPack")));
	TestFalse(TEXT("The base game is not a mod"), Listed.ContainsByPredicate([](const DFSimContent::FModInfo& Info) { return Info.PackId == 0; }));

	FDFSimSessionParams Template;
	Template.PlayerCount = 4;
	Template.MinPlayers = 2;
	Template.Seed = 77;
	FDFSimHostModel Model(Template);
	TestEqual(TEXT("The seats are the template's"), Model.GetPlayers(), 4);
	TestFalse(TEXT("No mod is chosen to begin with"), Model.IsChosen(Mod->PackId));

	// Without mods: the base game's table, in the template's values
	FDFSimSessionParams Params;
	FString Error;
	TestTrue(*FString::Printf(TEXT("Hosting with no mods (%s)"), *Error), Model.BuildParams(Params, Error));
	TestEqual(TEXT("No mod in the parameters"), Params.ContentPacks.Num(), 0);
	TestEqual(TEXT("The base game's hash"), static_cast<uint64>(Params.ContentHash), DFSim::FContent::MakeBase().Hash());
	TestTrue(TEXT("And the template's other values"), Params.Seed == 77 && Params.MinPlayers == 2 && Params.PlayerCount == 4);

	// With the sample mod chosen, and fewer seats
	Model.SetChosen(Mod->PackId, true);
	Model.SetPlayers(1);
	TestTrue(TEXT("Hosting with the mod"), Model.BuildParams(Params, Error));
	TestTrue(TEXT("The mod is in the parameters"), Params.ContentPacks.Num() == 1 && static_cast<uint64>(Params.ContentPacks[0]) == Mod->PackId);
	TestTrue(TEXT("With its table's hash"), static_cast<uint64>(Params.ContentHash) != DFSim::FContent::MakeBase().Hash());
	TestTrue(TEXT("One seat, and the players to start cannot be more"), Params.PlayerCount == 1 && Params.MinPlayers == 1);
	TestEqual(TEXT("The seats stay between 1 and 16"), (Model.SetPlayers(99), Model.GetPlayers()), 16);

	// A peer builds the game from those parameters alone
	TestTrue(TEXT("A simulation can be made from them"), DFSimContent::MakeSessionSimulation(Params).IsValid());

	// Taking the mod out again, and a template that starts with a mod chosen
	Model.SetChosen(Mod->PackId, false);
	TestFalse(TEXT("Not chosen any more"), Model.IsChosen(Mod->PackId));
	FDFSimSessionParams WithMod;
	WithMod.ContentPacks.Add(static_cast<int64>(Mod->PackId));
	FDFSimHostModel Started(WithMod);
	TestTrue(TEXT("A mod of the template is chosen to begin with"), Started.IsChosen(Mod->PackId));

	// The settings: the template's to begin with, kept between limits, and in the parameters
	FDFSimSessionParams Settings;
	Settings.PlayerCount = 3;
	Settings.MinPlayers = 0;
	Settings.Seed = 9;
	Settings.InputDelay = 6;
	Settings.TickRate = 20;
	FDFSimHostModel Configured(Settings);
	TestEqual(TEXT("A template that waits for every seat starts with every seat"), Configured.GetStart(), 3);
	TestTrue(TEXT("The other settings are the template's"), Configured.GetSeed() == 9 && Configured.GetInputDelay() == 6 && Configured.GetTickRate() == 20);
	Configured.SetPlayers(5);
	TestEqual(TEXT("Waiting for every seat goes on as the seats change"), Configured.GetStart(), 5);
	Configured.SetStart(2);
	Configured.SetPlayers(4);
	TestEqual(TEXT("Waiting for fewer stays the same"), Configured.GetStart(), 2);
	Configured.SetPlayers(1);
	TestEqual(TEXT("But never for more than the seats"), Configured.GetStart(), 1);
	TestEqual(TEXT("The start is at least one"), (Configured.SetStart(0), Configured.GetStart()), 1);
	Configured.SetPlayers(4);
	Configured.SetStart(3);
	Configured.SetSeed(1234);
	Configured.SetInputDelay(2);
	Configured.SetTickRate(60);
	TestTrue(*FString::Printf(TEXT("Hosting with the settings (%s)"), *Error), Configured.BuildParams(Params, Error));
	TestTrue(TEXT("They are in the parameters"), Params.PlayerCount == 4 && Params.MinPlayers == 3 && Params.Seed == 1234 && Params.InputDelay == 2 && Params.TickRate == 60);
	TestTrue(TEXT("The parameters can run a game"), Params.IsValid());
	TestEqual(TEXT("The input delay stays between 0 and 30"), (Configured.SetInputDelay(99), Configured.GetInputDelay()), 30);
	TestEqual(TEXT("The tick rate stays between 1 and 120"), (Configured.SetTickRate(0), Configured.GetTickRate()), 1);

	// A chosen mod that is not there cannot host, and the reason names it
	Model.SetChosen(0x1234567812345678ull, true);
	TestFalse(TEXT("A mod that is not there cannot host"), Model.BuildParams(Params, Error));
	TestTrue(TEXT("The reason names it"), Error.Contains(TEXT("1234567812345678")));
	return true;
}

bool FDFSimContentSavesTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	const UDFSimContentPack* Mod = LoadObject<UDFSimContentPack>(nullptr, TEXT("/DFSim/SampleMod/DA_SampleModPack.DA_SampleModPack"));
	TestNotNull(TEXT("The sample mod's pack loads"), Mod);
	if (Mod == nullptr)
	{
		return false;
	}
	FString Error;
	FContent Content;
	const uint64 Mods[] = { Mod->PackId };
	TestTrue(TEXT("The base game and the mod"), DFSimContent::BuildContent(Mods, Content, Error));
	FFactorySimulation Sim(11, Content);

	// A game of the base game lists no pack, and a game with the mod lists it
	TArray<uint64> Packs;
	FFactorySimulation(11).GetContentPacks(Packs);
	TestEqual(TEXT("The base game lists none"), Packs.Num(), 0);
	Sim.GetContentPacks(Packs);
	TestTrue(TEXT("With the mod it lists the mod, and not the base game"), Packs.Num() == 1 && Packs[0] == Mod->PackId);

	// A snapshot lists the mod and loads into a simulation made from its list alone
	for (uint32 Tick = 0; Tick < 5; ++Tick)
	{
		Sim.Step(nullptr, 0);
	}
	const FSnapshot Snapshot = FSnapshot::Capture(Sim, FFactorySimulation::Version);
	TestTrue(TEXT("The snapshot lists the mod"), Snapshot.ContentPacks == Packs);
	FByteWriter Writer;
	Snapshot.Write(Writer);
	FByteReader Reader(Writer.Bytes);
	FSnapshot Loaded;
	TestTrue(TEXT("It reads back"), FSnapshot::Read(Reader, Loaded) && Loaded.ContentPacks == Packs);
	TUniquePtr<ISimulation> Restored = DFSimContent::MakeSnapshotSimulation(Loaded, 11, FFactorySimulation::Version);
	TestTrue(TEXT("A simulation is made from the list, at the snapshot's state"), Restored.IsValid() && Restored->Hash() == Sim.Hash() && Restored->GetTick() == 5);

	// Loading it into the base game's simulation is refused: Restore checks that the packs are the ones listed
	FFactorySimulation BaseOnly(11);
	TestFalse(TEXT("Not into a simulation of other content"), Snapshot.Restore(BaseOnly, FFactorySimulation::Version));

	// A snapshot that lists a mod this peer lacks is refused, naming it
	FSnapshot Lacking = Snapshot;
	Lacking.ContentPacks[0] = 0x1234567812345678ull;
	AddExpectedError(TEXT("Cannot load this game"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("A save needing a mod this peer lacks is not loaded"), DFSimContent::MakeSnapshotSimulation(Lacking, 11, FFactorySimulation::Version).IsValid());

	// A replay lists them too: a simulation made from its list plays it
	FReplay Replay;
	Replay.SimVersion = FFactorySimulation::Version;
	Replay.Seed = 11;
	Replay.ContentPacks = Packs;
	TUniquePtr<ISimulation> Played = DFSimContent::MakeReplaySimulation(Replay);
	TestTrue(TEXT("A replay with the mod gets a simulation with it"), Played.IsValid());
	if (Played.IsValid())
	{
		TArray<uint64> PlayedPacks;
		Played->GetContentPacks(PlayedPacks);
		TestTrue(TEXT("Of the mod's content"), PlayedPacks == Packs);
	}
	Replay.ContentPacks.Reset();
	TUniquePtr<ISimulation> Plain = DFSimContent::MakeReplaySimulation(Replay);
	TestTrue(TEXT("And one with none gets the base game's"), Plain.IsValid());
	Replay.ContentPacks = { 0x1234567812345678ull };
	AddExpectedError(TEXT("Cannot load this game"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("A replay needing a mod this peer lacks is not played"), DFSimContent::MakeReplaySimulation(Replay).IsValid());
	return true;
}

bool FDFSimContentCompileTest::RunTest(const FString& Parameters)
{
	using namespace DFSim;

	// A pack of two items, a recipe and three structures, listed in no order
	{
		FAssetMaker Maker;
		UDFSimItemDef* Ore = Maker.Item(7, 50);
		UDFSimItemDef* Bar = Maker.Item(3);
		UDFSimRecipeDef* Smelt = Maker.Recipe(10, Ore, 2, Bar, 1);
		UDFSimStructureDef* Furnace = Maker.Structure(20, Smelt);
		UDFSimStructureDef* Furnace2 = Maker.Structure(9, Smelt, 1, 2);
		UDFSimStructureDef* Chest = Maker.Structure(5, nullptr, 8, 0);
		const UDFSimContentPack* Pack = Maker.Pack({ Ore, Bar }, { Furnace, Furnace2, Chest });

		FContent Content;
		FString Error;
		TestTrue(*FString::Printf(TEXT("It compiles (%s)"), *Error), DFSimContent::Compile(*Pack, Content, Error));
		TestEqual(TEXT("Three kinds"), Content.Num(), 3);
		TestEqual(TEXT("Two items"), Content.NumItems(), 2);
		TestEqual(TEXT("Items are in the order of their ids: the bar first"), static_cast<int32>(Content.GetItem(1).Id), 3);
		TestEqual(TEXT("Then the ore"), static_cast<int32>(Content.GetItem(2).Id), 7);
		TestEqual(TEXT("With its stack size"), static_cast<int32>(Content.GetItem(2).StackSize), 50);
		TestEqual(TEXT("Kinds too: the chest first"), static_cast<int32>(Content.GetDef(1).Id), 5);
		TestEqual(TEXT("Then the slower furnace"), static_cast<int32>(Content.GetDef(2).Id), 9);
		TestEqual(TEXT("Then the other"), static_cast<int32>(Content.GetDef(3).Id), 20);
		TestTrue(TEXT("The chest has no recipe"), Content.GetRecipe(Content.GetMachine(Content.GetDef(1))) == nullptr);
		const FRecipe* Recipe = Content.GetRecipe(Content.GetMachine(Content.GetDef(2)));
		TestNotNull(TEXT("A furnace has one"), Recipe);
		TestTrue(TEXT("The furnaces share it"), Recipe == Content.GetRecipe(Content.GetMachine(Content.GetDef(3))));
		if (Recipe != nullptr)
		{
			TestEqual(TEXT("Ticks"), static_cast<int32>(Recipe->Ticks), 10);
			TestEqual(TEXT("It takes the ore, by the runtime index of the ore"), static_cast<int32>(Recipe->Inputs[0].Item), 2);
			TestEqual(TEXT("Two of it"), static_cast<int32>(Recipe->Inputs[0].Amount), 2);
			TestEqual(TEXT("And makes the bar"), static_cast<int32>(Recipe->Outputs[0].Item), 1);
		}
		TestEqual(TEXT("A recipe's stacks are its lines: one input"), static_cast<int32>(Content.GetMachine(Content.GetDef(2)).InputSlots), 1);
		TestEqual(TEXT("One output"), static_cast<int32>(Content.GetMachine(Content.GetDef(2)).OutputSlots), 1);
		TestEqual(TEXT("A chest has the stacks it says"), static_cast<int32>(Content.GetMachine(Content.GetDef(1)).InputSlots), 8);
		TestTrue(TEXT("A simulation takes it"), FFactorySimulation(1, Content).Hash() != 0);

		// The same assets in another order give the same table
		const UDFSimContentPack* Reversed = Maker.Pack({ Bar, Ore }, { Chest, Furnace2, Furnace });
		FContent Again;
		TestTrue(TEXT("The reversed pack compiles"), DFSimContent::Compile(*Reversed, Again, Error));
		TestEqual(TEXT("Listing order changes nothing"), Again.Hash(), Content.Hash());
	}

	// Two packs: a mod with the same numbers as the base game, and a recipe of the mod that takes the base game's item
	{
		FAssetMaker Maker;
		UDFSimItemDef* Ore = Maker.Item(1, 50);
		UDFSimStructureDef* Chest = Maker.Structure(1, nullptr, 8, 0);
		UDFSimItemDef* ModBar = Maker.Item(1);
		UDFSimRecipeDef* Smelt = Maker.Recipe(10, Ore, 2, ModBar, 1);
		UDFSimStructureDef* ModFurnace = Maker.Structure(1, Smelt);
		UDFSimContentPack* BasePack = Maker.Pack({ Ore }, { Chest });
		UDFSimContentPack* ModPack = Maker.Pack({ ModBar }, { ModFurnace });
		ModPack->PackId = 0xabcdef0123456789ull;

		const UDFSimContentPack* Both[] = { ModPack, BasePack };
		FContent Content;
		FString Error;
		TestTrue(*FString::Printf(TEXT("The two compile (%s)"), *Error), DFSimContent::Compile(Both, Content, Error));
		TestEqual(TEXT("Two kinds"), Content.Num(), 2);
		TestEqual(TEXT("Two items"), Content.NumItems(), 2);
		TestEqual(TEXT("The base game's kind first, whatever the order given"), Content.GetDef(1).Pack, static_cast<DFSim::PackId>(0));
		TestEqual(TEXT("Then the mod's"), Content.GetDef(2).Pack, ModPack->PackId);
		TestEqual(TEXT("Both have the number 1"), static_cast<int32>(Content.GetDef(2).Id), 1);
		TestEqual(TEXT("Items the same"), Content.GetItem(2).Pack, ModPack->PackId);
		const FRecipe* Recipe = Content.GetRecipe(Content.GetMachine(Content.GetDef(2)));
		TestNotNull(TEXT("The mod's furnace has its recipe"), Recipe);
		if (Recipe != nullptr)
		{
			TestEqual(TEXT("It takes the base game's ore"), static_cast<int32>(Recipe->Inputs[0].Item), 1);
			TestEqual(TEXT("And makes the mod's bar"), static_cast<int32>(Recipe->Outputs[0].Item), 2);
		}
		const UDFSimContentPack* Reversed[] = { BasePack, ModPack };
		FContent Again;
		TestTrue(TEXT("The other order compiles"), DFSimContent::Compile(Reversed, Again, Error));
		TestEqual(TEXT("The order of the packs changes nothing"), Again.Hash(), Content.Hash());
		TestTrue(TEXT("A simulation takes the two"), FFactorySimulation(1, Content).Hash() != 0);

		TestFalse(TEXT("The mod alone cannot say where the ore is"), DFSimContent::Compile(*ModPack, Content, Error));
		TestTrue(TEXT("It says so"), Error.Contains(TEXT("not in a pack of the set")));
		UDFSimContentPack* Same = Maker.Pack({}, {});
		Same->PackId = ModPack->PackId;
		const UDFSimContentPack* Twice[] = { ModPack, Same };
		TestFalse(TEXT("Two packs with one pack id"), DFSimContent::Compile(Twice, Content, Error));
		TestTrue(TEXT("It says the pack id"), Error.Contains(TEXT("same pack id")));
	}

	// What is refused, and why
	{
		FAssetMaker Maker;
		FContent Content;
		FString Error;

		UDFSimItemDef* A = Maker.Item(1);
		UDFSimItemDef* B = Maker.Item(1);
		UDFSimStructureDef* Chest = Maker.Structure(1, nullptr, 1, 0);
		TestFalse(TEXT("Two items with one id"), DFSimContent::Compile(*Maker.Pack({ A, B }, { Chest }), Content, Error));
		TestTrue(TEXT("It says the id"), Error.Contains(TEXT("same id")));
		TestEqual(TEXT("And nothing is left of the table"), Content.Num(), 0);

		UDFSimStructureDef* Chest2 = Maker.Structure(1, nullptr, 1, 0);
		TestFalse(TEXT("Two structures with one id"), DFSimContent::Compile(*Maker.Pack({ A }, { Chest, Chest2 }), Content, Error));

		UDFSimItemDef* Zero = Maker.Item(0);
		TestFalse(TEXT("An id of zero"), DFSimContent::Compile(*Maker.Pack({ Zero }, { Chest }), Content, Error));
		UDFSimItemDef* Huge = Maker.Item(70000);
		TestFalse(TEXT("An id past 16 bits"), DFSimContent::Compile(*Maker.Pack({ Huge }, { Chest }), Content, Error));
		TestFalse(TEXT("A stack of nothing"), DFSimContent::Compile(*Maker.Pack({ Maker.Item(1, 0) }, { Chest }), Content, Error));

		UDFSimItemDef* Ore = Maker.Item(2);
		UDFSimItemDef* Other = Maker.Item(3);
		UDFSimStructureDef* Miner = Maker.Structure(2, Maker.Recipe(1, nullptr, 0, Ore, 1));
		TestFalse(TEXT("A batch of one tick"), DFSimContent::Compile(*Maker.Pack({ Ore }, { Miner }), Content, Error));

		UDFSimStructureDef* Smelter = Maker.Structure(2, Maker.Recipe(5, Other, 1, Ore, 1));
		TestFalse(TEXT("An item the pack does not have"), DFSimContent::Compile(*Maker.Pack({ Ore }, { Smelter }), Content, Error));
		TestTrue(TEXT("It names the recipe's trouble"), Error.Contains(TEXT("not in a pack of the set")));

		UDFSimRecipeDef* Empty = Maker.Make<UDFSimRecipeDef>();
		Empty->Ticks = 5;
		TestFalse(TEXT("A recipe that makes nothing"), DFSimContent::Compile(*Maker.Pack({ Ore }, { Maker.Structure(2, Empty) }), Content, Error));

		UDFSimRecipeDef* Twice = Maker.Recipe(5, Ore, 1, Ore, 1);
		const FDFSimRecipeLine Repeated = Twice->Outputs[0];
		Twice->Outputs.Add(Repeated);
		TestFalse(TEXT("An item twice on one side"), DFSimContent::Compile(*Maker.Pack({ Ore }, { Maker.Structure(2, Twice) }), Content, Error));

		UDFSimRecipeDef* NoItem = Maker.Recipe(5, nullptr, 0, Ore, 1);
		NoItem->Outputs[0].Item = nullptr;
		TestFalse(TEXT("A line without an item"), DFSimContent::Compile(*Maker.Pack({ Ore }, { Maker.Structure(2, NoItem) }), Content, Error));

		UDFSimStructureDef* Idle = Maker.Structure(2, nullptr, 0, 0);
		TestFalse(TEXT("A structure that holds nothing"), DFSimContent::Compile(*Maker.Pack({ Ore }, { Idle }), Content, Error));

		UDFSimContentPack* Holes = Maker.Pack({ Ore }, { Chest });
		Holes->Items.Add(nullptr);
		TestFalse(TEXT("An empty entry in the pack"), DFSimContent::Compile(*Holes, Content, Error));
		TestFalse(TEXT("A pack without structures"), DFSimContent::Compile(*Maker.Pack({ Ore }, {}), Content, Error));
	}
	return true;
}

#if WITH_EDITOR
bool FDFSimContentRegistryTest::RunTest(const FString& Parameters)
{
	// The base game's registry is the file next to its assets, and every asset of the base pack passes the validation against it
	FDFSimRegistry Registry;
	FString Error;
	TestTrue(*FString::Printf(TEXT("The base registry loads (%s)"), *Error), Registry.Load(FDFSimRegistry::GetBasePath(), Error));
	const UDFSimContentPack* Pack = LoadObject<UDFSimContentPack>(nullptr, DFSimContent::BasePackPath);
	TestNotNull(TEXT("The base pack loads"), Pack);
	if (Pack != nullptr)
	{
		FDataValidationContext Context;
		TestTrue(TEXT("The pack is valid"), Pack->IsDataValid(Context) == EDataValidationResult::Valid);
		for (const UDFSimItemDef* Item : Pack->Items)
		{
			FDataValidationContext ItemContext;
			TestTrue(*FString::Printf(TEXT("%s is valid"), *Item->GetName()), Item->IsDataValid(ItemContext) == EDataValidationResult::Valid);
			TestEqual(*FString::Printf(TEXT("%s is in the registry"), *Item->GetName()), Registry.CheckItem(Item->GetFName(), Item->Id), FString());
		}
		for (const UDFSimStructureDef* Structure : Pack->Structures)
		{
			FDataValidationContext StructureContext;
			TestTrue(*FString::Printf(TEXT("%s is valid"), *Structure->GetName()), Structure->IsDataValid(StructureContext) == EDataValidationResult::Valid);
			TestEqual(*FString::Printf(TEXT("%s is in the registry"), *Structure->GetName()), Registry.CheckStructure(Structure->GetFName(), Structure->Id), FString());
		}
	}

	// What the registry refuses
	TestFalse(TEXT("A name that is not there"), Registry.CheckItem(TEXT("Cheese"), 9).IsEmpty());
	TestFalse(TEXT("A name with another id"), Registry.CheckItem(TEXT("DA_Ore"), 9).IsEmpty());
	TestFalse(TEXT("A structure with another id"), Registry.CheckStructure(TEXT("DA_Belt"), 2).IsEmpty());
	TestEqual(TEXT("The next item id"), Registry.NextItemId(), 4);
	TestEqual(TEXT("The next structure id"), Registry.NextStructureId(), 6);

	// An id given up is never given again, even to the name that had it
	FDFSimRegistry Retired = Registry;
	Retired.Items.Remove(TEXT("DA_Gear"));
	Retired.RetiredItems.Add(3);
	TestTrue(TEXT("Still consistent"), Retired.Check().IsEmpty());
	TestFalse(TEXT("The retired id is refused"), Retired.CheckItem(TEXT("DA_Gear"), 3).IsEmpty());
	TestFalse(TEXT("To any other name too"), Retired.CheckItem(TEXT("DA_Cog"), 3).IsEmpty());
	TestEqual(TEXT("And the next id is past it"), Retired.NextItemId(), 4);

	FDFSimRegistry Clash = Registry;
	Clash.Items.Add(TEXT("Cheese"), 1);
	TestFalse(TEXT("Two names with one id"), Clash.Check().IsEmpty());
	FDFSimRegistry Both = Registry;
	Both.RetiredItems.Add(1);
	TestFalse(TEXT("An id both in use and retired"), Both.Check().IsEmpty());
	FDFSimRegistry Range = Registry;
	Range.Items.Add(TEXT("Huge"), 70000);
	TestFalse(TEXT("An id out of range"), Range.Check().IsEmpty());

	// Saved and read back, the same registry, entries in the order of their ids
	const FString Path = FPaths::ProjectIntermediateDir() / TEXT("DFSim/RegistryTest/Registry.json");
	TestTrue(TEXT("It saves"), Retired.Save(Path, Error));
	FDFSimRegistry Loaded;
	TestTrue(*FString::Printf(TEXT("And reads back (%s)"), *Error), Loaded.Load(Path, Error));
	TestEqual(TEXT("The same items"), Loaded.Items.Num(), Retired.Items.Num());
	TestEqual(TEXT("The same structures"), Loaded.Structures.Num(), Retired.Structures.Num());
	TestTrue(TEXT("The same retired ids"), Loaded.RetiredItems == Retired.RetiredItems);
	TestFalse(TEXT("A file that is not there is refused"), Loaded.Load(Path + TEXT(".missing"), Error));
	TestEqual(TEXT("The pack id is the base game's"), Loaded.Pack, static_cast<uint64>(0));

	// The pack id is written as 16 hex digits and read back whole, and a registry without one is refused
	{
		FDFSimRegistry Mod = Registry;
		Mod.Pack = 0xfedcba9876543210ull;
		const FString ModPath = FPaths::ProjectIntermediateDir() / TEXT("DFSim/RegistryTest/Mod/Registry.json");
		TestTrue(TEXT("A mod's registry saves"), Mod.Save(ModPath, Error));
		FString Text;
		TestTrue(TEXT("The file is there"), FFileHelper::LoadFileToString(Text, *ModPath));
		TestTrue(TEXT("With the pack id in hex"), Text.Contains(TEXT("\"pack\": \"fedcba9876543210\"")));
		FDFSimRegistry Back;
		TestTrue(TEXT("It reads back"), Back.Load(ModPath, Error));
		TestEqual(TEXT("With all 64 bits"), Back.Pack, 0xfedcba9876543210ull);

		const FString NoPack = FPaths::ProjectIntermediateDir() / TEXT("DFSim/RegistryTest/NoPack/Registry.json");
		TestTrue(TEXT("A file with no pack id"), FFileHelper::SaveStringToFile(TEXT("{ \"items\": {}, \"structures\": {}, \"retiredItems\": [], \"retiredStructures\": [] }"), *NoPack));
		TestFalse(TEXT("is refused"), Back.Load(NoPack, Error));
		TestTrue(TEXT("Saying why"), Error.Contains(TEXT("pack")));
		const FString BadPack = FPaths::ProjectIntermediateDir() / TEXT("DFSim/RegistryTest/BadPack/Registry.json");
		TestTrue(TEXT("A file with a pack id that is not hex"),
			FFileHelper::SaveStringToFile(TEXT("{ \"pack\": \"123456789012345g\", \"items\": {}, \"structures\": {}, \"retiredItems\": [], \"retiredStructures\": [] }"), *BadPack));
		TestFalse(TEXT("is refused too"), Back.Load(BadPack, Error));

		const uint64 First = FDFSimRegistry::MakePackId();
		TestTrue(TEXT("A new pack id is not the base game's"), First != 0);
		TestTrue(TEXT("And is not the same twice"), First != FDFSimRegistry::MakePackId());
	}

	// Giving a name an id and giving it up: the next id is past everything ever given, and a retired id stays retired
	{
		FDFSimRegistry Edited = Registry;
		FString Reason;
		TestEqual(TEXT("A new item gets the next id"), Edited.AddItem(TEXT("DA_Cog"), Reason), 4);
		TestEqual(TEXT("And the next after it"), Edited.AddItem(TEXT("DA_Rod"), Reason), 5);
		TestEqual(TEXT("A name that is in is refused"), Edited.AddItem(TEXT("DA_Cog"), Reason), 0);
		TestFalse(TEXT("With the reason"), Reason.IsEmpty());
		TestEqual(TEXT("A new structure gets the next id"), Edited.AddStructure(TEXT("DA_Pipe"), Reason), 6);
		TestEqual(TEXT("A name that is in is refused for a structure too"), Edited.AddStructure(TEXT("DA_Belt"), Reason), 0);
		TestEqual(TEXT("Giving up an item returns its id"), Edited.RetireItem(TEXT("DA_Cog"), Reason), 4);
		TestFalse(TEXT("It is out of the names"), Edited.Items.Contains(TEXT("DA_Cog")));
		TestTrue(TEXT("And on the retired list"), Edited.RetiredItems.Contains(4));
		TestEqual(TEXT("The next id is past it"), Edited.AddItem(TEXT("DA_Pin"), Reason), 6);
		TestEqual(TEXT("A name that is not in is refused"), Edited.RetireItem(TEXT("DA_Nothing"), Reason), 0);
		TestEqual(TEXT("Giving up a structure returns its id"), Edited.RetireStructure(TEXT("DA_Pipe"), Reason), 6);
		TestTrue(TEXT("Still consistent after all of it"), Edited.Check().IsEmpty());
	}

	// An asset with an id from the registry of its folder: a registry made in the plugin's content for the test, and assets that are not saved
	{
		const FString Folder = IPluginManager::Get().FindPlugin(TEXT("DFSim"))->GetContentDir() / TEXT("Test");
		const FString File = Folder / TEXT("Registry.json");
		FDFSimRegistry Empty;
		TestTrue(TEXT("An empty registry is made"), Empty.Save(File, Error));

		UDFSimItemDef* Ore = NewObject<UDFSimItemDef>(CreatePackage(TEXT("/DFSim/Test/DA_Ore")), TEXT("DA_Ore"), RF_Transient);
		UDFSimItemDef* Plate = NewObject<UDFSimItemDef>(CreatePackage(TEXT("/DFSim/Test/Sub/DA_Plate")), TEXT("DA_Plate"), RF_Transient);
		UDFSimStructureDef* Belt = NewObject<UDFSimStructureDef>(CreatePackage(TEXT("/DFSim/Test/DA_Belt")), TEXT("DA_Belt"), RF_Transient);
		TestTrue(*FString::Printf(TEXT("The first item is given an id (%s)"), *Error), Ore->AssignId(Error));
		TestEqual(TEXT("The first id"), Ore->Id, 1);
		TestTrue(TEXT("The second one, in a folder below, uses the registry above"), Plate->AssignId(Error));
		TestEqual(TEXT("The next id"), Plate->Id, 2);
		TestTrue(TEXT("A structure"), Belt->AssignId(Error));
		TestEqual(TEXT("Has its own count of ids"), Belt->Id, 1);
		TestTrue(TEXT("Asking again changes nothing"), Ore->AssignId(Error) && Ore->Id == 1);

		FDFSimRegistry Written;
		TestTrue(TEXT("What was given is in the file"), Written.Load(File, Error));
		TestEqual(TEXT("Two items"), Written.Items.Num(), 2);
		TestEqual(TEXT("The id of the plate"), Written.Items.FindRef(TEXT("DA_Plate")), 2);
		TestEqual(TEXT("The registry agrees with the asset"), Written.CheckItem(Ore->GetFName(), Ore->Id), FString());

		// A duplicate has the id of the original and a name the registry does not know: it takes a new one
		UDFSimItemDef* Copy = NewObject<UDFSimItemDef>(CreatePackage(TEXT("/DFSim/Test/DA_OreCopy")), TEXT("DA_OreCopy"), RF_Transient);
		Copy->Id = Ore->Id;
		TestTrue(TEXT("The copy is given an id"), Copy->AssignId(Error));
		TestEqual(TEXT("A new one"), Copy->Id, 3);

		// An asset whose name has an entry takes that id
		UDFSimItemDef* Same = NewObject<UDFSimItemDef>(CreatePackage(TEXT("/DFSim/Test/Other/DA_Plate")), TEXT("DA_Plate"), RF_Transient);
		TestTrue(TEXT("Taking the id of the entry"), Same->AssignId(Error));
		TestEqual(TEXT("It is the plate's"), Same->Id, 2);

		// Giving it up
		TestTrue(TEXT("The plate's id is given up"), Plate->ReleaseId(Error));
		TestEqual(TEXT("The asset has none"), Plate->Id, 0);
		TestTrue(TEXT("The file has it retired"), Written.Load(File, Error) && Written.RetiredItems.Contains(2) && !Written.Items.Contains(TEXT("DA_Plate")));
		TestTrue(TEXT("And it is not given again"), Plate->AssignId(Error) && Plate->Id == 4);
		TestFalse(TEXT("An asset that has no entry cannot give one up"), Belt->ReleaseId(Error) && Belt->ReleaseId(Error));

		// A folder with no registry refuses
		UDFSimItemDef* Lost = NewObject<UDFSimItemDef>(CreatePackage(TEXT("/Temp/DFSimTest/DA_Lost")), TEXT("DA_Lost"), RF_Transient);
		TestFalse(TEXT("No registry, no id"), Lost->AssignId(Error));
		TestTrue(TEXT("Saying why"), Error.Contains(TEXT("Registry.json")));
		UDFSimItemDef* Loose = NewObject<UDFSimItemDef>(GetTransientPackage(), TEXT("DA_Loose"));
		TestFalse(TEXT("An asset that is saved nowhere gets none"), Loose->AssignId(Error));

		IFileManager::Get().DeleteDirectory(*Folder, false, true);
	}

	// A mod's pack: in a folder with no registry it makes one with a new pack id, and what is made below it takes the same
	{
		const FString Folder = IPluginManager::Get().FindPlugin(TEXT("DFSim"))->GetContentDir() / TEXT("TestMod");
		IFileManager::Get().DeleteDirectory(*Folder, false, true);

		UDFSimContentPack* ModPack = NewObject<UDFSimContentPack>(CreatePackage(TEXT("/DFSim/TestMod/DA_ModPack")), TEXT("DA_ModPack"), RF_Transient);
		TestEqual(TEXT("A new pack has no pack id"), ModPack->PackId, static_cast<uint64>(0));
		TestTrue(*FString::Printf(TEXT("It is given one (%s)"), *Error), ModPack->AssignPackId(Error));
		TestTrue(TEXT("Which is not the base game's"), ModPack->PackId != 0);
		FDFSimRegistry Made;
		TestTrue(TEXT("A registry was made beside it"), Made.Load(Folder / TEXT("Registry.json"), Error));
		TestEqual(TEXT("With the pack's id"), Made.Pack, ModPack->PackId);
		TestTrue(TEXT("Asking again changes nothing"), ModPack->AssignPackId(Error) && Made.Load(Folder / TEXT("Registry.json"), Error) && Made.Pack == ModPack->PackId);

		UDFSimContentPack* Second = NewObject<UDFSimContentPack>(CreatePackage(TEXT("/DFSim/TestMod/Sub/DA_SecondPack")), TEXT("DA_SecondPack"), RF_Transient);
		TestTrue(TEXT("A pack below it uses that registry"), Second->AssignPackId(Error));
		TestEqual(TEXT("And has its pack id"), Second->PackId, ModPack->PackId);

		UDFSimItemDef* Cheese = NewObject<UDFSimItemDef>(CreatePackage(TEXT("/DFSim/TestMod/DA_Cheese")), TEXT("DA_Cheese"), RF_Transient);
		TestTrue(TEXT("An item of the mod is given an id"), Cheese->AssignId(Error));
		TestEqual(TEXT("From 1, as in every pack"), Cheese->Id, 1);
		UDFSimStructureDef* Mill = NewObject<UDFSimStructureDef>(CreatePackage(TEXT("/DFSim/TestMod/DA_Mill")), TEXT("DA_Mill"), RF_Transient);
		TestTrue(TEXT("And a structure"), Mill->AssignId(Error));
		Mill->Machine.InputSlots = 1;
		ModPack->Items.Add(Cheese);
		ModPack->Structures.Add(Mill);
		{
			FDataValidationContext Context;
			TestTrue(TEXT("The pack, its items and its structures agree with the one registry"), ModPack->IsDataValid(Context) == EDataValidationResult::Valid);
		}

		// An item that is in the base game's registry does not belong in the mod's pack
		UDFSimItemDef* Wrong = NewObject<UDFSimItemDef>(CreatePackage(TEXT("/DFSim/Base/Items/DA_Stray")), TEXT("DA_Stray"), RF_Transient);
		Wrong->Id = 5;
		ModPack->Items.Add(Wrong);
		{
			FDataValidationContext Context;
			TestTrue(TEXT("An item from another pack's folder is refused"), ModPack->IsDataValid(Context) == EDataValidationResult::Invalid);
			TestTrue(TEXT("Saying whose it is"), Context.GetIssues().Num() > 0 && Context.GetIssues()[0].Message.ToString().Contains(TEXT("registry of the pack")));
		}
		ModPack->Items.Pop();

		// A pack whose id is not its registry's is refused
		ModPack->PackId = 7;
		{
			FDataValidationContext Context;
			TestTrue(TEXT("A pack with another pack id than its registry"), ModPack->IsDataValid(Context) == EDataValidationResult::Invalid);
		}

		IFileManager::Get().DeleteDirectory(*Folder, false, true);
	}

	// An asset not saved anywhere has no registry to check against, and the other checks still apply
	{
		FAssetMaker Maker;
		FDataValidationContext Context;
		UDFSimItemDef* Good = Maker.Item(5);
		TestTrue(TEXT("A transient item is valid"), Good->IsDataValid(Context) == EDataValidationResult::Valid);
		FDataValidationContext BadContext;
		UDFSimItemDef* Bad = Maker.Item(0);
		TestTrue(TEXT("Unless its own numbers are wrong"), Bad->IsDataValid(BadContext) == EDataValidationResult::Invalid);
	}
	return true;
}
#endif

#endif

#if WITH_EDITOR
bool FDFSimContentStacksTest::RunTest(const FString& Parameters)
{
	UDFSimItemDef* Ore = NewObject<UDFSimItemDef>(GetTransientPackage());
	Ore->DisplayName = FText::FromString(TEXT("Iron Ore"));
	Ore->StackSize = 100;
	UDFSimItemDef* Plate = NewObject<UDFSimItemDef>(GetTransientPackage(), TEXT("DA_Plate"));
	Plate->StackSize = 3;
	UDFSimRecipeDef* Recipe = NewObject<UDFSimRecipeDef>(GetTransientPackage());
	Recipe->Ticks = 20;
	Recipe->Inputs.Add({ Ore, 2 });
	Recipe->Outputs.Add({ Plate, 1 });
	UDFSimStructureDef* Structure = NewObject<UDFSimStructureDef>(GetTransientPackage());
	Structure->Machine.Recipe = Recipe;
	Structure->Machine.HandOnInterval = 8;

	// A stack for each line, each up to the stack size of its item, with the name the designer gave it or the asset's
	FString Text = DFSimContent::DescribeStacks(*Structure);
	TestTrue(TEXT("The input stack"), Text.Contains(TEXT("Input stack 1: Iron Ore, 2 a batch, holds up to 100")));
	TestTrue(TEXT("The output stack, named by its asset"), Text.Contains(TEXT("Output stack 1: DA_Plate, 1 a batch, holds up to 3")));
	TestTrue(TEXT("The batch"), Text.Contains(TEXT("A batch takes 20 ticks.")));
	TestTrue(TEXT("The hand on"), Text.Contains(TEXT("Hands an item on every 8 ticks.")));

	// A limit lowers the capacity but never raises it past the stack size
	Structure->Machine.InputLimit = 40;
	Structure->Machine.OutputLimit = 5;
	Text = DFSimContent::DescribeStacks(*Structure);
	TestTrue(TEXT("A limit under the stack size"), Text.Contains(TEXT("Input stack 1: Iron Ore, 2 a batch, holds up to 40")));
	TestTrue(TEXT("A limit over it"), Text.Contains(TEXT("Output stack 1: DA_Plate, 1 a batch, holds up to 3")));

	// The recipe alone has no limits to apply
	Text = DFSimContent::DescribeStacks(*Recipe);
	TestTrue(TEXT("The recipe's stacks"), Text.Contains(TEXT("Input stack 1: Iron Ore")) && Text.Contains(TEXT("Output stack 1: DA_Plate")));
	TestTrue(TEXT("It hands nothing on"), Text.Contains(TEXT("Hands nothing on.")));

	// No recipe: the slots, which hold any item
	Structure->Machine.Recipe = nullptr;
	Structure->Machine.InputSlots = 8;
	Structure->Machine.InputLimit = 0;
	Structure->Machine.HandOnInterval = 0;
	Text = DFSimContent::DescribeStacks(*Structure);
	TestTrue(TEXT("Eight input stacks of anything"), Text.Contains(TEXT("8 input stacks of any item, each holds up to the stack size of its item")));
	TestTrue(TEXT("And no output"), Text.Contains(TEXT("No output stacks")));

	// A line with no item says so rather than failing
	Recipe->Inputs.Add({ nullptr, 1 });
	TestTrue(TEXT("An empty line"), DFSimContent::DescribeStacks(*Recipe).Contains(TEXT("(no item)")));
	return true;
}

bool FDFSimContentUnusedTest::RunTest(const FString& Parameters)
{
	FDFSimRegistry Registry;
	Registry.Items.Add(TEXT("DA_Ore"), 1);
	Registry.Items.Add(TEXT("DA_Gone"), 2);
	Registry.Items.Add(TEXT("DA_Plate"), 3);
	Registry.Structures.Add(TEXT("DA_Belt"), 1);
	Registry.Structures.Add(TEXT("DA_Lost"), 2);

	// The entries with no asset, in the order of their ids
	const TArray<FName> Items = Registry.UnusedItems({ TEXT("DA_Ore"), TEXT("DA_Plate"), TEXT("DA_NotInTheRegistry") });
	TestEqual(TEXT("One item has no asset"), Items.Num(), 1);
	TestTrue(TEXT("The one that has none"), Items.Num() == 1 && Items[0] == TEXT("DA_Gone"));
	const TArray<FName> Structures = Registry.UnusedStructures({});
	TestEqual(TEXT("With no assets all structures are unused"), Structures.Num(), 2);
	TestTrue(TEXT("In the order of their ids"), Structures.Num() == 2 && Structures[0] == TEXT("DA_Belt") && Structures[1] == TEXT("DA_Lost"));

	// The registries of this plugin have none: every entry has its asset
	for (const FString& Path : { FDFSimRegistry::GetBasePath(), FDFSimRegistry::GetBasePath().Replace(TEXT("/Base/"), TEXT("/SampleMod/")) })
	{
		TArray<FName> UnusedItems;
		TArray<FName> UnusedStructures;
		FString Error;
		TestTrue(*FString::Printf(TEXT("%s is checked (%s)"), *Path, *Error), FDFSimRegistry::FindUnused(Path, UnusedItems, UnusedStructures, Error));
		TestEqual(TEXT("No item without an asset"), UnusedItems.Num(), 0);
		TestEqual(TEXT("No structure without an asset"), UnusedStructures.Num(), 0);
	}
	return true;
}

namespace
{
	UPackage* MakePackage(TArray<UPackage*>& Made, const TCHAR* Name)
	{
		UPackage* Package = CreatePackage(Name);
		Made.Add(Package);
		return Package;
	}
} // namespace

bool FDFSimContentDuplicateTest::RunTest(const FString& Parameters)
{
	// A folder of its own is mounted, with a registry, so that assets made in memory under it have one to take their ids from
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DFSimDuplicateTest")) + TEXT("/");
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	IFileManager::Get().MakeDirectory(*(Root / TEXT("Mod")), true);
	// The mount point stays for the rest of the session, as the folder does not: taking it away makes the asset registry look for the assets that were made in it,
	// and log that it cannot
	if (!FPackageName::MountPointExists(TEXT("/DFSimTmp/")))
	{
		FPackageName::RegisterMountPoint(TEXT("/DFSimTmp/"), Root);
	}
	TArray<UPackage*> Made;
	TArray<UObject*> Assets;
	ON_SCOPE_EXIT
	{
		// The assets made in memory go before the folder does
		for (UObject* Asset : Assets)
		{
			if (Asset != nullptr)
			{
				FAssetRegistryModule::AssetDeleted(Asset);
				Asset->ClearFlags(RF_Public | RF_Standalone);
				Asset->MarkAsGarbage();
			}
		}
		for (UPackage* Package : Made)
		{
			Package->MarkAsGarbage();
		}
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	FString RegistryPath;
	FString Error;
	if (!FDFSimRegistry::CreateFor(TEXT("/DFSimTmp/Mod/DA_Ore"), RegistryPath, Error))
	{
		AddError(FString::Printf(TEXT("The registry could not be made: %s"), *Error));
		return false;
	}

	UDFSimItemDef* Ore = NewObject<UDFSimItemDef>(MakePackage(Made, TEXT("/DFSimTmp/Mod/DA_Ore")), TEXT("DA_Ore"), RF_Public | RF_Standalone);
	Ore->StackSize = 50;
	TestTrue(*FString::Printf(TEXT("The item gets an id (%s)"), *Error), Ore->AssignId(Error));
	UDFSimStructureDef* Belt = NewObject<UDFSimStructureDef>(MakePackage(Made, TEXT("/DFSimTmp/Mod/DA_Belt")), TEXT("DA_Belt"), RF_Public | RF_Standalone);
	Belt->Machine.HandOnInterval = 4;
	TestTrue(*FString::Printf(TEXT("The structure gets an id (%s)"), *Error), Belt->AssignId(Error));
	Assets.Add(Ore);
	Assets.Add(Belt);

	// A copy has the original's numbers and an id of its own, which the registry gave its name
	UDFSimItemDef* OreCopy = Cast<UDFSimItemDef>(StaticDuplicateObject(Ore, MakePackage(Made, TEXT("/DFSimTmp/Mod/DA_Ore2")), TEXT("DA_Ore2")));
	UDFSimStructureDef* BeltCopy = Cast<UDFSimStructureDef>(StaticDuplicateObject(Belt, MakePackage(Made, TEXT("/DFSimTmp/Mod/DA_Belt2")), TEXT("DA_Belt2")));
	Assets.Add(OreCopy);
	Assets.Add(BeltCopy);
	TestNotNull(TEXT("The item is copied"), OreCopy);
	TestNotNull(TEXT("The structure is copied"), BeltCopy);
	if (OreCopy != nullptr && BeltCopy != nullptr)
	{
		TestEqual(TEXT("The copy has the stack size"), OreCopy->StackSize, 50);
		TestEqual(TEXT("And the original's id is kept by the original"), Ore->Id, 1);
		TestEqual(TEXT("The copy has the next id"), OreCopy->Id, 2);
		TestEqual(TEXT("The structure's copy has the machine"), BeltCopy->Machine.HandOnInterval, 4);
		TestEqual(TEXT("And the next id"), BeltCopy->Id, 2);
		FDFSimRegistry Registry;
		TestTrue(*FString::Printf(TEXT("The registry reads (%s)"), *Error), Registry.Load(RegistryPath, Error));
		TestEqual(TEXT("It has the copy's item"), Registry.Items.FindRef(TEXT("DA_Ore2")), 2);
		TestEqual(TEXT("And its structure"), Registry.Structures.FindRef(TEXT("DA_Belt2")), 2);
		TestTrue(TEXT("The copy is valid"), Registry.CheckItem(OreCopy->GetFName(), OreCopy->Id).IsEmpty());
	}

	// A copy that is not saved anywhere (a transient one, as other tests make) keeps what it was given
	UDFSimItemDef* Loose = DuplicateObject(Ore, GetTransientPackage());
	TestEqual(TEXT("A transient copy keeps the id"), Loose->Id, Ore->Id);
	return true;
}
#endif
