# Authoring content in Unreal

How the factory's items, recipes and structures are made in the editor, as Data Assets, and how they become the table the simulation reads. Back to the [README](../README.md). What a table row means is in [Structure definitions](structure-definitions.md) and [The factory simulation](factory-simulation.md#content).

## The path from asset to simulation

1. **Author.** A designer makes one Data Asset per item, recipe and structure, and a pack asset that lists them.
2. **Compile.** `DFSimContent::Compile` (`DFSimFactoryRuntime`) turns a pack into a `DFSim::FContent`, the immutable table of ids and integers the simulation takes. It runs `FContent::Validate` on the result.
3. **Simulate.** The game gives the table to `FFactorySimulation`. Its hash goes into the hash and the saves of the simulation, so peers with different simulation fields do not play together, and the art is not part of it.

The simulation never sees a `UObject`. Compiling is done when the game asks for the content (`DFSimContent::GetBaseContent`, once, then kept), so no new file format is needed.

## The assets

All of them are `UDataAsset`s and none can be subclassed in Blueprint, so a mod is data and carries no logic. Each has a *Simulation* category, which the simulation depends on, and the structures and items an *Art* category, which it does not.

| Asset | Holds |
| --- | --- |
| `UDFSimItemDef` | The id, the stack size; a display name and an icon |
| `UDFSimRecipeDef` | The ticks of a batch, up to four input lines and one to four output lines (an item and an amount each). It has no id: a structure refers to the asset |
| `UDFSimStructureDef` | The id, whether it needs ore, its box (width, depth and height in cells, facing east), its ports (up to eight: a cell of the box, the face it is on, and whether it hands on), and its machine: the recipe it works, its input and output limits, the ticks between items handed on; a display name, an icon, a mesh and a material |
| `UDFSimContentPack` | The items and structures of a set of content: the base game, or a mod; and its pack id |

- **Stacks follow the recipe.** A machine that works a recipe has an input stack for each input line and an output stack for each output line, so nobody types the slot counts; only a machine with no recipe (a belt, a chest) says how many input stacks it has.
- **Listing is explicit.** A pack names its assets, so the set and its order are the same on every peer; nothing is found by scanning.
- **The order comes from the ids.** Items and structures are sorted by id (the pack id first, then the number in the pack), so the runtime index of each is its position, as in the built-in content. A recipe gets a row the first time a structure, taken in order of id, works it, and each structure has a machine row of its own in the same order. The order the assets were loaded or listed in changes nothing (a test lists a pack both ways).

## Ids and the registry

An id is permanent: never reused, never renumbered. It is given by the **registry** of the pack, a `Registry.json` kept in source control in the folder of the pack's assets:

```json
{ "pack": "0000000000000000", "items": { "DA_Ore": 1 }, "structures": { "DA_Belt": 1 }, "retiredItems": [], "retiredStructures": [] }
```

- **The pack id.** An id is two numbers: the id of the pack and the number in it (1 to 65535, counted by the registry for items and for structures separately). The base game is pack 0; a mod has a random 64-bit pack id, made when its registry is, so two mods never clash and nobody coordinates. It is written as 16 hex digits since a JSON number cannot hold 64 bits. A registry with no `pack` is refused.

- The name is the name of the asset. Every Data Asset is named `DA_<name>` (`DA_Ore`, `DA_Belt`, `DA_BasePack`), so the registry says `DA_Ore`. The asset stores the id too (a game has no registry: the ids are in the assets), and the editor refuses to save an asset whose id is not the registry's: a name that is not in it, another id, or an id that was retired.
- Giving an id up means moving it to the retired list, which keeps it from being given again, even to the same name. The registry checks itself (ids in range, no two names with one id, no id both in use and retired).
- The registry of an asset is the nearest `Registry.json` in its folder or above, so a mod has its own.
- The pack asset holds its pack id (`PackId`), and it is checked against the registry like an id: so is the registry of each item and structure the pack lists, which must be the pack's own (an asset taken from another pack's folder is refused, since it would take that pack's ids).

## Editor tools

Nobody types an id. A folder of content has a `Registry.json`, and the editor keeps it:

- **New assets.** *DFSim Item*, *DFSim Structure*, *DFSim Recipe* and *DFSim Content Pack* are in the content browser's New Asset menu, named `DA_New...` to start with. An item or a structure made there is given the next id nobody has had and its name goes into the registry in one step. In a folder with no registry nothing is made, and the message says to make one with a content pack there. A *DFSim Content Pack* takes the pack id of its folder's registry; in a folder with none (a new mod) it makes a `Registry.json` with a new random pack id and no entries, which is how a mod starts.
- **Give Id.** A button in the details panel of an item or a structure (*Registry*). If the name has an entry, the asset takes that id; if not (an asset made some other way, or a copy whose id could not be given), the name gets the next id. The registry file is written, and the asset must be saved too.
- **Duplicate.** *Duplicate* in the content browser on an item or a structure makes a new one: the copy has the original's numbers and the id the registry gives its new name (the next one nobody has had), and `Registry.json` is written, so the copy is valid at once and the two never share an id. A copy that is not saved anywhere, which the tests make, keeps what it was given. If the registry refuses (the copy was made where there is none), the copy has no id and the log says so: *Give Id* once there is one.
- **Stacks.** The details panel of a structure and of a recipe has a *Stacks* category under the properties: a line for each stack the machine ends up with, which the asset does not say anywhere (an input stack for each input line of the recipe, an output stack for each output line, or the input slots when it has no recipe), with the item, the amount a batch takes or gives, and how much the stack holds (its limit, or the stack size of its item when the limit is 0, and never more than that), then the ticks of a batch and of handing on. The text is made by `DFSimContent::DescribeStacks` (`DFSimContentSummary.h`) and the panel reads it as the asset is edited, so changing a line or a limit shows at once.
- **Give Pack Id.** The same button on a pack asset, for a pack that has none or was moved.
- **Retire Id.** The other button: the name leaves the registry and its id goes on the retired list for good, and the asset has no id. The asset is not deleted, but it is not valid until it is deleted or given a new id, so the check below finds it.
- **Check.** `-run=DFSimCheckContent [-Path=/DFSim/Base]` checks every content asset of the project and its plugins as saving it does (numbers, id against the registry, a pack by compiling it), lists what is wrong and exits with 1 if anything is. An asset in no pack is checked too. It also warns, for the registry of each pack it checks, of an entry that no asset has (`FDFSimRegistry::FindUnused`): an asset deleted without giving up its id, whose name still holds the id, so that a new asset by that name would take it and whatever refers to the old kind (a save, a replay, another mod) would find the new one. It is a warning and not an error, as nothing is wrong with the content as it is; the fix is to move the id to the retired list (`retiredItems`, `retiredStructures`) in `Registry.json`, or to restore the asset.

```bash
UnrealEditor-Cmd.exe <project>.uproject -run=DFSimCheckContent -unattended -nullrhi -nosplash
```

The registry is written without a source control checkout, so a registry that is read-only is refused with its path.

## Validation

- Each asset checks its own numbers (ranges, a recipe with 0 to 4 inputs and 1 to 4 outputs, every line with an item and an amount, no item twice on a side) and its id against the registry; these are `IsDataValid` of the assets, which Unreal runs when an asset is saved and in a data validation pass.
- The pack's validation is its compilation: whatever `Compile` refuses (a duplicate id, an item a recipe uses that is not in the pack, an empty entry, a table that fails `FContent::Validate`) is reported on the pack.
- A game does the same when it loads: a pack that does not compile is refused with the reason in the log.
- **Cooking checks too.** Each asset is checked as it is saved for a cook, and what is wrong is logged as an error (`Content is not valid, <asset>: <reason>`), which makes the cook fail: a pack that disagrees with its registry does not get into a build.

## The base game

The base game is a pack in the plugin's content, `/DFSim/Base/DA_BasePack`, with its items, recipes and structures in folders next to it and its `Registry.json`. `DFSimContent::GetBaseContent()` compiles it; if the pack cannot be loaded or compiled it logs an error and uses the built-in content, which is the same table, so a game still starts.

`FContent::MakeBase()` stays as the oracle for tests and for `ReplayTool`, which cannot load a `UObject`. A test (`DFSim.FactoryRuntime.Content.Base`) compiles the base assets and requires the same hash as `MakeBase()`, so the two cannot drift apart.

The assets were first made by a commandlet, which also checks that what it made compiles back to the built-in table:

```bash
UnrealEditor-Cmd.exe <project>.uproject -run=DFSimCreateBaseContent -unattended -nullrhi -nosplash
```

## What the view draws

`ADFSimFactoryView` draws one instanced mesh for each kind of structure and each kind of item of the running content (see [Viewing and building](factory-view.md)). The structure asset with the kind's id gives the `Mesh` and the `Material`; with no mesh the kind is a colored block. The art is not hashed and the simulation never reads it, so changing a mesh changes nothing that is simulated.

## The base game and its meshes

The base structures have meshes, `SM_Belt`, `SM_Miner`, `SM_Furnace`, `SM_Chest` and `SM_Assembler` in `Content/Base/Meshes`, and all use one material, `M_BaseVertexColor` in `Content/Base/Materials`, which shows the vertex colors as the base color. They are low-poly shapes of boxes and cylinders, each part with its own color: a flat belt with rails, a miner with a drill, a furnace with a dark mouth and a chimney, a chest with a lid and a latch, an assembler with a raised middle and an arm.

- **Made in code.** `DFSimCreateBaseContent` makes them (`DFSimBaseMeshes.cpp`, in `DFSimFactoryEditor`) with the rest of the base assets, so there is no modelling tool or source file to keep: to change a shape or a color, change the function and run the commandlet again. A mesh set by hand on a base structure is replaced by the generated one the next time the commandlet runs, so use it to remake the base assets and not to maintain them.
- **Made to the view.** A mesh is 100 units across, its middle at the origin and its floor at 0, facing +X, and its top is where the view puts the arrow and the items. A test checks each: inside its tile, on the ground, as high as the shape says.

## Adding a structure

1. Add the name and a new id to the pack's `Registry.json` (the next id is one past the highest ever given, retired ones included).
2. Make the structure asset (and the recipe and items it needs) in the pack's folder, named `DA_<name>` as in the registry, and fill in its machine.
3. Add the new assets to the pack.
4. Optionally give it a `Mesh` and a `Material` (a mesh the size of a tile, its origin on the floor in the middle); without them it is drawn as a block. The digit keys pick the first nine kinds in order of id.
5. Save: the validation says what is wrong. Nothing else in the simulation changes; a kind with a new mechanic needs a new component, which is code.

## The sample mod

`Content/SampleMod` (mounted as `/DFSim/SampleMod`) is a mod in the form of the content assets, to copy when making one. It is a pack with a pack id of its own, a *Steel* item, a *Foundry* structure and the recipe it works, *Cast Steel*: two of the **base game's plates** make one steel in 40 ticks. The recipe is what a mod does with another pack's items, so the pack is only complete with the base game, and the tools know it: a pack with a pack id other than 0 is validated, and so compiled, together with the base pack (`UDFSimContentPack::IsDataValid`).

- **The folder.** `Registry.json` (the pack id, `DA_Steel` as item 1 and `DA_Foundry` as structure 1), `DA_SampleModPack`, and `Items`, `Recipes` and `Structures` with an asset each. The registry and its pack id are in source control and must not be made again: a new one would be another mod.
- **Made with the tools of an author.** `DFSimCreateSampleMod` (`UnrealEditor-Cmd.exe <project>.uproject -run=DFSimCreateSampleMod -unattended -nullrhi -nosplash`) makes the assets the way the editor does: the pack takes the pack id of its folder's registry (a new random one when there is none, which is how the first run made it), and each item and structure takes the next id from it. It is safe to run again: assets are updated, the pack id and the ids stay, and it ends by checking that the mod compiles with the base game. It is for making the sample, not for maintaining it: edit the assets in the editor once they exist.
- **Not in the game unless chosen.** Nothing references it and the cook setting names `/DFSim/Base` only, so a game does not cook it; a session uses it when the host names its pack id (see Mods in a session), and a packaged game that should offer it has to cook it like the base pack. The foundry has a mesh of its own (`Meshes/SM_Foundry`, made like the base game's, with the base game's vertex color material), so the view draws it as a model when the mod is in the game.
- **Tested.** `DFSim.FactoryRuntime.Content.SampleMod`: the pack and its registry agree and are valid with the base game, it compiles with it to six kinds and four items with the mod's last, it is refused without the base game (no plate to cast), and in a world made from both, two plates on a belt into the foundry make one steel in a chest.

## Several packs

`DFSimContent::Compile` takes one pack or a set of them (the base game and the mods of a session). The table is sorted by (pack id, number), so the runtime index of a kind does not depend on the order the packs are given in, and a pack may use the items of another in its recipes (a mod's furnace can take the base game's ore). Two packs with one pack id are refused. A save names a pack by its position among the packs of the content, which the content hash fixes (one byte), and the content hash includes the pack ids. The save, a snapshot or a replay, also lists the pack ids of the mods it was made with, so the content can be found first: see Saves and replays.

The [sample mod](#the-sample-mod) is a pack that uses another's items. The view draws each kind with the art of the structure asset in its own pack, the base game's or a mod's, and a kind whose asset has no mesh is a colored block.

## Mods in a session

The host chooses the mods of a game and the peers learn them from it, and fetch the ones they lack (`DFSimContentSession.h`).

- **The host names them.** `DFSimContent::SetUpSession(Params, PackIds, Error)` builds the content of the base game and those mods and puts the pack ids (`ContentPacks`) and the hash of the table they make (`ContentHash`) in the session's parameters, which every peer receives when the game starts, and a peer that joins late receives with its snapshot. The parameters are all there is of "advertising" so far: a lobby that shows a game's mods before connecting needs the online services and is not built.
- **Every peer builds the same table, or does not play.** `DFSimContent::MakeSessionSimulation(Params)` is the simulation factory of the factory game. It finds each pack by its pack id, compiles them with the base game and compares the hash with the host's. A mod a peer does not have is fetched from the host (see Fetching a mod). What cannot be had is refused with the reason given (the error is logged, the peer does not start the game, and the network subsystem says so): a mod the host cannot give, and a different version of a mod the peer has installed, which makes another table. Without it the peer would desync at the first checkpoint, or worse, not at all until the mod's kind is used.
- **Finding a pack.** The pack id is a hidden tag of the pack in the asset registry (`DFSimPackId`), so a pack is found by its pack id without loading the others; only the packs of the session are loaded. If the registry has not found it yet (a game that has just started scans in the background), one synchronous scan is made before it is called missing. In a packaged game a mod pack has to be cooked, like the base game's (see below). A mod pack saved before the tag existed has to be saved again.
- **A mod is a set, in no order.** The table is sorted by (pack id, number), so listing the mods in another order makes the same game. A pack id twice, 0, or one nobody has is refused.
- **Trying it.** `-DFSimMods=<pack id>,<pack id>` on the host of a playtest or a smoke run (`-DFSimPlay`, `-DFSimSmoke -DFSimFactory`) uses the mods, and the other peers are not told: `Scripts/RunListenServerSmoke.py --factory --mods` plays with the sample mod this way, with the client starting from the host's parameters alone, and `--late` joins a game in progress with it too. Both check that the peers have the same content hash and six kinds. With `--fetch` the client hides the mod (`-DFSimHideMods=<pack id>`: it is not listed and not found, as if it were not installed), so it has to get it from the host, and the script checks the log for that, in a game from the start and in one joined late.

## Fetching a mod

A peer that lacks a mod the host's game names asks the host for it and plays when it has it, where it would otherwise refuse the game. It is `DFSimContent::SetUpNetwork` (`DFSimContentSession.h`) that sets a network subsystem up for the factory game: the simulation factory, and the three functions of `UDFSimNetworkSubsystem::SetContentTransfer` (which of the session's pack ids this peer cannot find, the bytes of a pack for the host to give, and a place for the peer to keep what it receives).

- **What is sent is the data the simulation reads** (`DFSimModBundle.h`): for each item its id, stack size and name; for each recipe its ticks and its lines, which name an item by pack id and id, so a mod's recipe can use the base game's items; for each structure its id, whether it needs ore, its box and its ports, the recipe it works (by position, so two structures that work one recipe asset still work one recipe) and its machine numbers. The sample mod is a few hundred bytes. The art is not in it: a structure's bundle names the assets it draws with (its mesh and material, by path), and the bundle names the mod's *art package* by its hash (see below).
- **The peer makes a pack of it** (a transient `UDFSimContentPack`, with the pack id), which `FindModPack` finds when no installed pack has that pack id; the rest is as for an installed mod. Its recipes and structures are made when it is first asked for, because they may use items of other fetched packs. The table the peer then builds is checked against the host's hash, as always, so a bundle that does not make the host's table is refused like another version of a mod.
- **The flow.** When the game starts (or the bundle of a game in progress begins to arrive) the peer asks for each pack it lacks over its link (`ServerRequestContent`), and the host sends it in 16 KiB chunks, four a frame, the same way as the late join bundle. The peer holds what the other peers send meanwhile (messages and changes of who plays a seat) and hands them to its game, in order, when it starts. The other peers wait for it as for any peer in lockstep. A late joiner gets the mods in parallel with its bundle, and joins when it has both.
- **The host gives only what its own game names**, as long as the pack is in its asset registry or was fetched itself, at most 1 MiB; anything else is refused, and the peer is told and does not play. A bundle is data and nothing that runs, its counts and sizes are bounded (4,096 of items, recipes and structures; 16 lines of a recipe; names of 128 characters; paths of 256) and the numbers are checked by the compiler like any pack's, so a bundle can make a peer play its game and nothing else; the art it names is what the next section is about. A peer still joins only hosts it trusts to run its game.
- **Tests.** `DFSim.FactoryRuntime.Content.Fetch` hides the sample mod, shows that the game cannot be built, that cut, padded, mislabeled and absurd bundles are refused and keep nothing, that a stack of no size is refused by the compiler, and that the real bundle builds the host's table with the host's hash, makes a simulation, and is sent on as the same bytes. The two processes are `RunListenServerSmoke.py --factory --fetch` and `--factory --fetch --late`.
- **The art is a package of its own** (`DFSimArtPackage.h`): a pak of the assets the mod's structures draw with, which a peer asks the host for after the bundle, as another piece of content, and the host gives it by the hash the bundle named. It is a separate piece so that what a mod draws with can grow (animations, effects) without the bundle growing a format for each: whatever the engine can load from a pak can be art, once the checks below allow its kind.
  - **Making one.** `python Scripts/MakeArtPak.py --engine <engine folder> [--mod SampleMod]` packs the art of a mod (everything in its folder that is not a `DA_` asset) into `<pack id>.pak`, with the paths of its files from the plugin's `Content` folder. The host looks for it in `Saved/DFSimArt` of the project and in the plugin's `Art` folder (the sample's is there); a mod with none has no art to send and its structures are drawn as blocks on a peer that fetched it. What the script packs is uncooked, which only an editor of the same engine can load: a game needs the cooked files of its platform (`--cooked <folder>`), and a package is for the platform it was made for, so a host serves only the peers of its own platform. A peer of another platform needs its own source (a workshop), which is not done.
  - **What a peer checks** before it mounts one, in `DFSimArtPackage.cpp`: the bytes are the hash the bundle named; every file in the pak is an asset file (`uasset`, `uexp`, `ubulk`, `uptnl`: no config, library or script) under a folder of the plugin's content, which the mount point of the pak cannot leave; no file replaces one that is installed (a package whose files are all installed adds nothing and is not mounted, which is the case for the sample in this project); and, once it is mounted, every asset in it is a static mesh, material, material instance or texture, and imports only the engine's modules for those, the engine's content, the game's, and itself. A package that fails any of it is unmounted and deleted, the peer plays the mod as blocks, and the log says why. A path in a bundle must be a package path under `/DFSim/` or `/Engine/`.
  - **Kept on disk.** A fetched package is kept in `Saved/DFSimArt/Fetched` by its hash, and is checked against the hash and the rules again and mounted the next time a bundle names it, so it is fetched once. `-DFSimHideMods` does not hide it, and the smoke run clears the folder.
  - **What is not a boundary yet.** Those checks keep a package to the kinds of art, but they read what a package says it holds, not what loading it does: they are a first line, and a host that is a stranger is not to be trusted with a peer until the load is isolated or the packages come from a source that vets them (the workshop). Effects and animations need more kinds on the list, each of which is a decision of its own.
- **Not done.** Fetched mods (their data) live in memory for the process; they are not kept between sessions, though their art package is. A peer with another version of an installed mod is refused, not given the host's. A mod structure that works a recipe asset another pack's structure also works is sent with its own copy of the recipe, so the peer's table has two recipes where the host's has one and it is refused (the sample mod has none). The loaders of saves and replays do not fetch, as there is no host to ask. Only one chunk of a bundle has been sent in a test, the sample's, and a host refusing a request has no test. The two-process smoke fetches the sample's art package but, as the sample's files are installed in the same project, does not mount it: the mounting is tested in `DFSim.FactoryRuntime.Content.Art`, which makes packages with UnrealPak and mounts them where their files are not installed.

## Making the Landscape of a map

The Landscape a map is baked from does not have to be set up by hand. The terrain tools of the editor share their values in Project Settings, Plugins, **DFSim Terrain** (`UDFSimTerrainSettings`): the size of the map in cells, the origin of its corner, the side of a cell, the zero level, the tolerance, and the names of the Blocked and Ore layers with the folder their layer infos are saved in. They are the values the bake takes (`-Width`, `-OriginX`, `-CellSize`, `-Zero`, `-BlockedLayer` and the rest), so a Landscape made with them is one the bake reads.

**Tools > DFSim > Create Terrain Landscape** (`DFSimLandscapeTools::CreateLandscape`, on the open map, one undo step) makes a Landscape that covers the map: a quad is a cell (so a lattice point of the terrain is a vertex), its corner is the origin of the map, the actor sits at the zero level and is flat there (every point at level 0, the bake gives a plain buildable map as it is), and a step of its heightmap is a 128th of a meter, so a sculpted hill can be put on whole meters. It is made of components of 63 quads, as many as the map needs. It has the two paint layers, as layer info assets in the folder of the settings (the ones already there are kept), which do not blend with each other, so ore can be painted on blocked ground. It refuses, and says why, when the map already has a Landscape or the layers are not named apart. It is tested on a world made in memory: the bake reads what it makes as flat, a hill sculpted and a layer painted on it come out of the bake, and a map moved from the origin, raised and not a meter a cell is covered too.

**Tools > DFSim > Check Terrain Heights** lists every point of the map's lattice that the bake would refuse for its height, where the bake says only the first: not on the Landscape, not a whole number of levels within the tolerance, under level 0 once the zero level is taken off, or at the build height (`DFSimTerrain::CheckHeights`, the same tests as `Bake` in the same order, and `DFSimLandscapeTools::CheckHeights` on a world). Each is a line in the Output Log with the point, its height and the level it would be moved to, and a notification says how many there are. **Snap Terrain Heights** (`DFSimLandscapeTools::SnapHeights`) moves them in the heightmap of the Landscape to that level, the nearest whole one kept from 0 to the build height, in one write of the area that holds them, and says how many it moved; the points that were right are not touched, and a second snap moves nothing. It refuses before it touches anything, and says why, when the map runs off the Landscape, or when a point to move is not on a vertex of the Landscape (a cell that is not a quad wide, or an origin off the grid: the height there is a mix of vertices, so it cannot be set). It is not an undo step: save the map first. A Landscape made by the tool above reaches 256 meters over its actor, so its heights cannot get to the build height (1000 levels), which only the check of a Landscape with a bigger Z scale can find; the check and the snap for that are tested on the plain data (`DFSim.FactoryRuntime.Terrain.CheckHeights`) and the rest on a Landscape (inside `DFSim.FactoryEditor.LandscapeTools`).

**Tools > DFSim > Show Terrain Preview** (a toggle) draws in the viewports of the open map what the bake will read (`DFSimTerrainPreview`): the lattice of the map as lines between neighboring points at the heights the bake gets (green when both points are right, orange when either is not, the border thicker), a red marker on each point the bake would refuse (a purple one, at the zero level, where the Landscape has no height), a red cross on each cell that will be blocked and a yellow diamond on each cell that will have ore. It is made from the same sampler the bake reads through, with the layers of the settings (without them, when the Landscape lacks one, so the heights still show), twice a second, so sculpting and painting show as they are done; the Output Log says in a line what it shows (cells, blocked, ore, points refused) when that changes. It is drawn with debug lines, so it is a view only: nothing is saved in the map. What is drawn is made apart from the drawing and tested in `DFSim.FactoryEditor.TerrainPreview` (the lines, their colors and heights, the markers and the counts) and, through a sculpted and painted Landscape, in `DFSim.FactoryEditor.LandscapeTools`; the drawing in a viewport has not been looked at.

Not done: a Landscape in a World Partition map (the tool spawns one Landscape, not the proxies of a grid) and the bake from the editor ([roadmap](roadmap.md)).

## Baking terrain

The terrain of a map ([The factory simulation](factory-simulation.md#terrain)) is baked from the map's Landscape, in the editor, into a `UDFSimTerrainAsset` (the bytes of a `DFSim::FTerrain`, with its size and hash shown). The commandlet:

```
UnrealEditor-Cmd.exe <project> -run=DFSimBakeTerrain -Map=/Game/Maps/Factory -Out=/Game/Factory/DA_FactoryTerrain
    [-Width=32 -Depth=32] [-OriginX=0 -OriginY=0] [-CellSize=100] [-Zero=0] [-Tolerance=0.05]
    [-BlockedLayer=Blocked] [-OreLayer=Ore]
```

- **Heights.** The lattice point X, Y is at `Origin + (X, Y) * CellSize` in world units (a cell is a meter, 100 units), and its height is read from the Landscape's heightmap in the editor (not from collision, which a commandlet has not built), in meters counted from `-Zero`. A World Partition map is loaded whole first, since its Landscape comes in pieces. The Landscape has to be authored on whole-meter heights: a height more than the tolerance (5 cm) from a whole number is refused, naming the point, because rounding a free-form Landscape would leave a structure off the ground it is drawn on. A height under the zero level or at the build height is refused too, and so is a point the Landscape has no height at. The log says which quads the Landscape covers and which the map needs.
- **Blocked and ore** are paint layers of the Landscape, named by `-BlockedLayer` and `-OreLayer`: the weight at the middle of a cell, at 0.5 or over, makes it blocked or have ore. A layer that is not named is not used (everything buildable, no ore) and one that is named and not on the Landscape is an error.
- **Exit and log.** It exits with 1 and says why when the map is missing or has no Landscape, or the bake is refused; with 0 it logs the size and hash of the terrain it saved.
- **What is tested.** `DFSimTerrain::Bake` and the asset are (the stair, the threshold, a layer left out, whole meters and the tolerance, the zero level, the limits, a missing point, and a baked plateau that runs in a simulation). The reading of a Landscape is too, by `DFSim.FactoryEditor.BakeLandscape`, on a Landscape made in memory with stepped hills and two painted layers: every lattice point is at the height of its quad (columns along X, rows along Y), the painted patches are the blocked cells and the ore and nothing else, an origin moves the map over the Landscape, and a missing layer, a map running off the Landscape and a world with no Landscape are refused with the reason. The commandlet has also been run on a default World Partition map with a flat Landscape. Not tried: a Landscape of several proxies or with edit layers, and a map in a real project with hills.
- **Not done.** A Landscape of several proxies is read through all of them but has not been tried, nor one with edit layers; and a size other than the prototype's 32 by 32 needs the simulation to grow.

## Terrain in a session

The terrain of a game ([Baking terrain](#baking-terrain)) is named in the session's parameters like a mod is, by its hash (`TerrainHash`, 0 for the terrain the seed makes).

- **Found by its hash.** `UDFSimTerrainAsset` has its hash as a tag in the asset registry (`DFSimTerrainHash`), so `DFSimContent::FindTerrain(Hash, ...)` loads only that asset, and `ListTerrains` lists them by name. A terrain is refused, with the reason, when no asset has the hash, the bytes are not terrain or are not that hash, or it is not the size of the game (32 by 32 cells).
- **The host names it.** `SetUpSession(Params, Mods, Error, TerrainHash)` checks that the terrain is there and puts its hash in the parameters. `-DFSimTerrain=<hash>` does it for a playtest or a smoke run (the hash is the one the bake logs), together with `-DFSimMods` (`SetUpSessionFromCommandLine`), and the host screen has a list of the terrain assets with "Made from the seed" first.
- **Every peer makes the simulation on it** (`MakeSessionSimulation`), or none, with "missing terrain" in the log, when it lacks the asset: unlike a mod, a terrain is not sent by the host, because it belongs to a map and every peer has the maps of the game (in a packaged game the asset has to be in the cook).
- **Saves and replays** record the world id, so a loader makes the simulation on the same terrain or refuses with the same message.
- **What is tested.** `DFSim.FactoryRuntime.Terrain.Session`: the lookup by hash and its refusals, the host, a peer with and without the terrain, and a snapshot and a replay that keep their world. The host screen's terrain list and the command line were built but not tried in a game.

## Saves and replays

A snapshot (`FSnapshot`) and a replay (`FReplay`) list the pack ids of the mods of the game, ascending, besides the base game (`ContentPacks`; the simulation lists them: `ISimulation::GetContentPacks`, which the factory simulation answers from its content, and the lockstep client's recorder and `FSnapshot::Capture` copy). To load one, `DFSimContent::MakeSnapshotSimulation` and `MakeReplaySimulation` build the content from the list and make a simulation of it, or refuse: a mod the peer lacks is named in the log ("Cannot load this game: missing mods: ..."), and a snapshot whose state does not load into that content (another version of a mod) is refused by the same checks as before (the hash and the tick). `FSnapshot::Restore` also refuses a simulation of other packs than the snapshot lists, so a state cannot be loaded into the wrong content. The readers refuse pack id 0, ids that do not ascend and a count the bytes cannot hold. The format versions of both went to 2, and a file of version 1 is refused: nothing is released that wrote one, and there are no migrations (see Not built yet). A game with no mods writes an empty list. Version 3 adds the world id (`ISimulation::GetWorldId`, 0 by default): the factory simulation answers the hash of its terrain when it was given one and 0 for the terrain its seed makes. A snapshot and a replay record it, `Restore` refuses a simulation in another world, and `MakeSnapshotSimulation` and `MakeReplaySimulation` find the terrain by it (see [Terrain in a session](#terrain-in-a-session)).

## The host screen

`DFSimHostScreen.h` (private to the module) is a screen over the viewport where the host chooses the game's mods and its seats before hosting: a checkbox for each mod pack the asset registry knows (`DFSimContent::ListModPacks`, by asset name, with the pack id; the base game is not listed), a radio button for the terrain (the seed's, or a terrain asset: `ListTerrains`), the settings of the game (the seats, how many players it waits for before it starts, the seed with a Random button, the input delay in ticks and the tick rate) and a Host button. It is a model, `FDFSimHostModel`, which holds the choices and makes the session parameters from them (`BuildParams`, which is `SetUpSession` on the chosen mods, in ascending pack id order, on top of the values of a template), and a Slate widget over it. When the mods cannot make a game (one that is chosen and not there) the screen says why in red and stays; otherwise it goes away and hands the parameters to its caller, which hosts. The mods and settings of the template (`-DFSimMods`, `-DFSimPlayers`, `-DFSimMinPlayers`, `-DFSimSeed`) are what the screen starts with. Each setting is kept between its limits (seats 1 to 16, players to start 1 to the seats, input delay 0 to 30, tick rate 1 to 120), a game that waits for every seat keeps waiting for every seat as the seats change, and parameters that cannot run a game are refused with a message.

The playtest shows it with `-DFSimHostScreen` (see [Playtest](playtest.md)); with `-DFSimPlayExit` and `-DFSimPlayShot` it saves a screenshot of the screen after three seconds and exits after five. The model is tested (`DFSim.FactoryRuntime.Content.HostModel`: the listing, the parameters with and without the sample mod, seats, the settings and their limits, a mod that is not there). The widget was looked at in a screenshot and its buttons were not clicked in any test.

What is not there: nothing checks a mod's version beyond the table it makes, and the screen is plain: the checksum interval and catch-up limit are not offered, there is no menu before it, and it only hosts (joining is still `open <address>`).

## Not built yet

- Mods: art for a mod's items (the structures have it), art packages for the platforms a host is not on, and the isolation of what a package loads, keeping the data of fetched mods between sessions, giving a peer the host's version of a mod it has another version of, and fetching when a save or a replay is loaded. A mod in a plugin of its own, with its own mount point: the engine does not find a plugin inside another plugin's folder, so the sample is a folder of the DFSim plugin for now.
- The art beyond the mesh and the material: the icons and display names are not used by anything but the on-screen help, the ghost of a structure is its mesh with a green or red see-through material and not yet its own art, and a mesh that is not the size of a tile is not scaled to fit. Items are still drawn as colored blocks, as the base game has no art for them.
- A binary bake of the table, and migrations for saves from an older release.
- Packaging needs a project setting: the base pack is loaded by path, which nothing references, so the project that packages the game has to cook it. Its `Config/DefaultGame.ini` has
  ```ini
  [/Script/UnrealEd.ProjectPackagingSettings]
  +DirectoriesToAlwaysCook=(Path="/DFSim/Base")
  ```
  (a cook was run with it: the pack and its assets are cooked, and a registry that disagrees fails the cook). The plugin cannot set it for the project.

## Tests

- `DFSim.FactoryRuntime.Content.Base`: the base assets compile to the built-in table (same hash, same ids) and a world made from either has the same hash.
- `Compile`: ids in order whatever the listing order, a recipe shared by two structures, stacks from the recipe, two packs with the same numbers (the order given changes nothing, a recipe of the mod takes the base game's item, two packs with one pack id are refused), and every way a pack is refused.
- `Session`: pack ids written and read, a mod found by its pack id and no other, the content of the base game with mods (missing ones named, the pack id 0 and a mod twice refused), the host's parameters and a peer building the same table from them, and a peer refused when its table has another hash, when it lacks the mod, and a game with no mods as the base game's.
- `SampleMod`: the sample mod is valid and compiles with the base game, and a foundry of it casts steel from the base game's plates.
- `Stacks`: the stacks of a machine as text: a line for each recipe line, the name the designer gave an item or its asset's, a limit under the stack size and over it, the recipe alone, the slots of a machine with no recipe, and a line with no item.
- `Unused`: the entries of a registry that no asset has, in the order of their ids, and that the base game's registry and the sample mod's have none.
- `Duplicate`: in a folder of its own with a registry, a copy of an item and of a structure has the original's numbers and the next id, the registry has the copy, and a copy that is not saved keeps the id.
- `Boxes`: a structure with a box and two ports compiles to the table's box and ports, another box is another hash, the bundle of the pack makes a peer the same table, and a box that is not one (no width, wider than a chunk, taller than the limit), a port off its face, two that hand on and too many ports are each refused with a reason.
- `Registry`: the base registry and the base assets agree, every way the registry refuses an id, a save and a load, the pack id (16 hex digits, 64 bits back, refused when missing or not hex), a mod's pack making its own registry, and the checks of the assets themselves.
