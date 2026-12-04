# Roadmap

What is left to do, in one place. Each item is small enough for one change; the order inside a section is a suggestion, not a promise. The detail of each lives on the page it names, and an item is removed here when it is built (and its page updated). Back to the [README](../README.md).

## Contents

- [Next up](#next-up)
- [Feel of the game](#feel-of-the-game)
- [View and building](#view-and-building)
- [Playtest and hosting](#playtest-and-hosting)
- [Mods and art](#mods-and-art)
- [Editor and content tools](#editor-and-content-tools)
- [Not verified yet](#not-verified-yet)
- [The simulation at scale](#the-simulation-at-scale)

## Next up

The things the playtests showed or that block the next ones.

- [x] **Your own placement shows at once.** A click shows a blue ghost where it was made until the command has run (the input delay plus a tick), and then the structure, or nothing when the simulation refused it. Local to the view; see [Pending placements](factory-view.md#pending-placements). Not looked at in a running game yet.
- [x] **Send a command as soon as it is issued**: the input of a tick is issued just before the tick runs, so a command queued between ticks is in the next tick's message and runs a tick sooner (`FLockstepClient`, see [The lockstep layer](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/lockstep.md#the-client)). The message leaves a little later, so the network has up to one tick less to deliver it: the input delay chosen from the round trip (next) is what keeps that safe.
- [ ] **Choose the input delay from the measured round trip**, so a LAN game gets 1 or 2 ticks and a bad connection more. Today it is a fixed setting of the host screen.
- [ ] **Collision for the player.** The first-person player walks through structures and ground slabs on a flat, black-skied grid. Avatars collide with the collision of each kind's art ([Requirements](requirements.md#the-view)).
- [ ] **Joining from the game**, not only `open <address>`: an address box and a Join button, and `localhost` working (it may resolve to the IPv6 address while the host listens on IPv4, which made a join fail silently).

## Feel of the game

- [ ] Items on belts drawn interpolated between ticks, never stepped ([Budgets](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/budgets.md)).
- [ ] The status line's readout (frames, ticks a second, time of the last build) used to find where a slowdown comes from; decide whether it stays on in a release.
- [ ] A sky, light and ground that read as a place, in place of the black background and dark slabs.
- [ ] Sound and effects as presentation cues by kind (never in the simulation or the hash, see [Structure definitions](structure-definitions.md)).

## View and building

- [ ] The ghost with the structure's own art, and a mesh that is not the size of a tile scaled to fit ([Authoring content](content-assets.md#not-built-yet)).
- [ ] Art for items (they are colored blocks), icons and display names used by a menu rather than only the on-screen help.
- [ ] A build menu in place of the digit keys, which pick the first nine kinds.
- [ ] Placing more than one at a time (drag a line of belts), and picking a tile to take down with a preview of what goes.
- [ ] The streamed view: the view draws a fixed 32 x 32 grid today; the plan is chunks around the camera, Nanite instancing, a streamed Landscape and picking by trace ([Requirements](requirements.md)).
- [ ] Animations and effects: nothing draws them yet. The art package leaves room for them, and each kind has to be added to the allowlist on purpose (see Mods and art).

## Playtest and hosting

- [ ] The host screen offers the checksum interval and the catch-up limit, and has a menu before it.
- [ ] `-DFSimNoThrottle`: reword its page to say the simulation keeps its pace while the frame rate of a background window can still drop (what it was seen to do), and decide whether it should be the default for the playtest launcher ([Playtest](playtest.md)).
- [ ] Widget tests for the host screen (the buttons were looked at in a screenshot, not clicked in a test).
- [ ] A lobby and a platform session service (EOS, the consoles' own): a game is found and joined by address only, and nobody can see a list of games.
- [ ] Fetching when a save or a replay is loaded (there is no host to ask now).

## Mods and art

From [Authoring content](content-assets.md#not-built-yet), in the order that seems to matter:

- [ ] **Isolate what a package loads**, or take packages only from a source that vets them (the workshop). The checks on an art package read what it says it holds, not what loading it does; until then a host that is a stranger is not to be trusted with a peer.
- [ ] Packages for the platforms a host is not on, and cooked packages (`MakeArtPak.py --cooked` has not been tried). Paks are per platform.
- [ ] Art for a mod's items, and more kinds of art on the allowlist (animations, effects), each its own decision.
- [ ] Keep the data of fetched mods between sessions (the art package is kept; the data is not).
- [ ] Give a peer the host's version of a mod it has another version of (it is refused now).
- [ ] A recipe asset shared by structures of two packs is sent with a copy, so the peer's table has two recipes and is refused.
- [ ] A mod in a plugin of its own, with its own mount point (the engine does not find a plugin inside another plugin's folder).
- [ ] Tests: a host refusing a request, more than one chunk of a bundle, and the two-process smoke mounting a package whose files are not installed.

## Editor and content tools

- [ ] Look at the Stacks panel in a running editor (it is tested as text, not seen), and *Duplicate* from the content browser (tested through `StaticDuplicateObject`).
- [ ] `DFSimCheckContent -Path=/DFSim` finds 0 assets while the unfiltered run finds them all: find out why.
- [ ] The editor tools of [Structure definitions](structure-definitions.md): the box, ports and sockets shown in the viewport with handles, once they exist.
- [ ] Packaging: the base pack has to be in `DirectoriesToAlwaysCook` of the project that packages the game; a check that fails the cook when it is not.
- [ ] A binary bake of the table, and migrations for saves from an older release ([The factory simulation](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#not-built-yet)).

## Not verified yet

Done, but only partly checked, and worth a look before they are built on:

- Mouse look and walking were tried by hand once; no test covers the devices (the functions behind them are tested). The red ghost has not been seen on screen, only covered by the `CheckPlace` test.
- Art package mounting is covered in `DFSim.FactoryRuntime.Content.Art` but not by the two-process smoke, and not on a cooked game.
- The allowlist of what an art package may import was built by trial, not from a list of what is safe.
- `-DFSimNoThrottle` applies and logs, and fixed the slowdown on the machine it was tried on; why it helped (which of its levers) is not known, and it was not reproduced by a bot run.

## The simulation at scale

The factory simulation is still the prototype: a fixed 32 x 32 grid, one machine component, every entity scanned every tick. The plan to reach 100+ kinds, a 4 km world of 1 m cells and 1,000,000 structures is the [order of work](requirements.md#order-of-work) in Requirements and scale, which has the reasons and the open questions; the steps are listed here with where each stands. Each is its own change and keeps the existing tests and the cross-compiler check green.

| Step | State |
| --- | --- |
| 1. Budgets: tick rate, memory and CPU per tick | First pass done ([Budgets](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/budgets.md)); to be confirmed on a console dev kit |
| 2. The definitions table and component dispatch | First version done: items, kinds and one machine component read from a table ([Structure definitions](structure-definitions.md#what-is-built)) |
| 3. Units, the chunked world, entities, the spatial index, boxes, the support rule, baked terrain | Entities are in (dense slots, generations, free list, links) on the 32 x 32 grid, and so are the units (cells, boxes, floor division; [Units and cells](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#units-and-cells)) and the chunk index (dense chunks sorted by height, with placement, lookup and range queries; [The chunk index](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#the-chunk-index)), the simulation places by box through the index, structures stand on surfaces at levels with parents and child counts ([Levels and surfaces](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#levels-and-surfaces)), the terrain is data with heights and kinds of ground ([Terrain](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#terrain)), and kinds have ports that decide what hands on to what ([Boxes and ports](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#boxes-and-ports)); the rest is not |
| 4. The active set, scheduling and staggering | Not started |
| 5. Avatar interaction: per-seat inventories and interact commands | Not started |
| 6. The incremental, per-chunk hash, then chunked and streamed snapshots | Not started |
| 7. The effects component and mod behaviors (attributes, tags, effects, validation, per-mod cost readout) | Not started; after 6, as its state must be in the hash and snapshots |
| 8. The streamed view | Not started (see View and building) |
| 9. Terraforming structures (fill kinds with a top surface) | Not started |
| 10. Power and fluid networks | Not started; after the steps above |
| 10b. Bulk transport: a rail system (track network, trains, stations) | Not started; a network like power and fluids, with the trains as entities in the hash ([Later: bulk transport](requirements.md#later-bulk-transport-rail)) |
| 11. Scale tests: 1,000,000 structures, a view test scene, an ARM64 build, a synthetic world of mod structures | Not started |

Step 3 is the foundation and holds the most pieces. They go one at a time, each tested on its own (units and coordinates, the chunked world and its index, and boxes with rotation and placement by box, and item ports, are done):

- [ ] **Boxes and ports in the content**: the Data Assets, the compiler and the mod bundle carry the box and ports, and the view draws a large structure over its box with a ghost of the same size (done), but the base content and the sample mod have none ([Authoring content](content-assets.md#not-built-yet)). The ghost and the view do not show ports, and the picked tile is the box's lowest column and row, not its middle.
- [ ] **More of ports and sockets**: sockets (the surfaces others stand on, with tags, for the support rule), more than one output port (needs the state of which it gave to last, hashed), port types for power, fluids and rail, and up and down ports once there are levels ([Structure definitions](structure-definitions.md)).
- [ ] **Hanging conduits and the rest of stacking**: structures stand on the ground or a surface, with levels, parents and child counts, and a removal that is refused while others stand on it (done: [Levels and surfaces](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#levels-and-surfaces)). Belts and inclines are done: a kind that hangs is held by its links to a structure that stands, with the search on removal, and an incline connects two levels at one level of rise in two cells of run ([Hanging conduits and inclines](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#hanging-conduits-and-inclines); `bHanging` is in the Data Assets, the compiler and the mod bundle; the base game's belt hangs and the sample mod has an *Incline* and a *Decline*). Left: seamless building of belts, after the prototype (a belt hangs down by its weight when nothing holds it, so a line is built from the higher place to the lower and goes down slopes and cliffs with no Incline or Decline picked; now the player picks the kind, and a belt held by a link stays at the level of the link), vertical conveyors and tubes (up and down ports, which meet nothing yet), an incline in the base game (so far the sample mod has them), inclines that carry the avatar, surfaces with tags and places (sockets). The base game has a surface kind, the *Floor* (three cells by three and a level tall; [Stacking](requirements.md#stacking); `bSurface` is in the Data Assets, the compiler and the mod bundle).
- [ ] **Levels in the view and the input**: the scene draws the ground level only, the ghost and the click do not name a level, and a bot builds on the ground ([Viewing and building](factory-view.md)).
- [ ] **Terrain in a game**: the data, its bytes, the rules, the saves, the terrain asset and the bake from a Landscape are done ([Terrain](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#terrain), [Baking terrain](content-assets.md#baking-terrain)); the session, the host screen, saves and replays use a terrain asset by its hash ([Terrain in a session](content-assets.md#terrain-in-a-session)); every peer is assumed to have the terrain asset, as the maps ship with the game (the host sending it to joining peers is after the MVP, like fetched mods); left are a map in a real project with hills run through the bake (a hilly one with paint layers, one of several proxies and one with edit layers are tested; edit layers need an editor that renders to compose, see [Baking terrain](content-assets.md#baking-terrain)), the tools for authoring the Landscape (a Landscape for the map is made by **Tools > DFSim > Create Terrain Landscape**, see [Making the Landscape of a map](content-assets.md#making-the-landscape-of-a-map); **Tools > DFSim > Check Terrain Heights** and **Snap Terrain Heights** list and fix the heights the bake refuses; **Show Terrain Preview** draws what the bake will read; **Bake Terrain** bakes it from the editor; a World Partition map is covered, but the tool makes a single Landscape actor, not the proxies of a grid, which a map past the prototype's 32 by 32 will need), and levels above the ground in the view and the input (the view draws and picks the ground and what stands on it at the ground's height, see [The terrain in the view](factory-view.md#the-terrain-in-the-view); structures on surfaces are drawn, aimed at and built on, and the bot builds at the ground level, but a real game has a surface once a mod sets `bSurface`).

Loose ends of the prototype that belong with these:

- [ ] **Symmetry of a kind**, not a priority yet: a kind says how it looks turned, so what is the same turned is drawn the same. A conveyor belt looks the same facing north or south and east or west (a half turn changes nothing but the way the items go), so it has two looks, and a platform or a floor has no orientation and always looks the same, one look, whatever way it was placed. It would be a field of the kind that the view reads, to draw the mesh and the ghost in the look that facing gives (so a mesh need not be made for four facings, and a structure with no orientation does not turn when the player rotates); whether the simulation also folds the facings that look the same into one (so one thing has one way to say it in a command, a replay and a save) is to be decided, since the facing of a belt is also the way it carries.

- [ ] **Bulk transport networks (rail)**, after the world rework and the active set: track pieces with rail ports and an incrementally kept graph, trains as entities that move by whole units a tick along it, stations that load and unload through ports, schedules as data, and the view interpolating the trains. The design constraints and the questions to settle (collisions and signals, riding, cargo size, a piece taken down under a train, a cap on trains) are in [Requirements](requirements.md#later-bulk-transport-rail).
- [ ] Stacks packed so that only the structures that have many pay for them (every slot reserves as many as the machine with most has, 8, today; [The factory simulation](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#entities)).
- [ ] Tombstones for retired kinds and migrations for saves from an older release, with a binary bake of the table.
- [ ] Open questions the steps depend on, to settle before the step that needs them: the world's exact side and the chunk and World Partition cell sizes, the removal search budget, whether the space under a slope must be buildable, how many of the 1,000,000 structures work at once and whether belts need a compressed lane model ([Open questions](requirements.md#open-questions)).
