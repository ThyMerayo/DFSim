# Viewing and building

Drawing the running factory and letting the local player build in it. Everything here lives in `DFSimFactoryRuntime` and only reads the simulation or queues commands, so it can never change what is simulated. Back to the [README](../README.md).

## Contents

- [Viewing the factory](#viewing-the-factory)
- [Building](#building)

## Viewing the factory

### The view actor

`ADFSimFactoryView` (`DFSimFactoryView.h`) draws the running session's factory as a player standing in it sees it (first person), or from above (**Tab** switches), with one instanced mesh for each of these:

- the ground, the ore, the arrows that show which way what hands items on faces, and the gauges that show how full a store is;
- each **kind of structure** of the session's content, whatever kinds it has;
- each **kind of item**, drawn as a small block on a belt.

A kind is drawn with the mesh and the material of its structure asset in the base pack (matched by id, see [Authoring content](content-assets.md)). A structure asset without a mesh is drawn as a colored block of the engine's cube, (the base game's structures have meshes, see [Authoring content](content-assets.md#the-base-game-and-its-meshes)). A mesh is made to the size of a tile (100 units, with its origin on the floor at the middle of the tile) and is turned to face the way the structure faces; its arrow and its items go on top, at its highest point. A store drawn as a block grows as it fills.

It spawns or sits in a level and makes itself the local player's view: a perspective camera at the height of an eye (1.7 tiles) in the middle of the grid, or, from above, an orthographic camera looking straight down at the whole grid. It brings its own lights and fixed exposure for levels that have none, and redraws whenever the simulation has run a tick. It only reads the simulation (`GetSimulation()`), never writes it, so what is on screen can never change what is simulated.

### The scene

What is drawn is worked out separately from drawing. `DFSimView::BuildFactoryScene` (`DFSimFactoryScene.h`) turns the simulation into plain transforms for the layers, for each kind of structure and for each kind of item, a function of the state alone, so it is tested without rendering (`DFSim.FactoryRuntime.View.Scene`: counts per kind, arrow directions, item positions, tile-size scaling, removal, a kind drawn as a mesh). How each kind looks is an `FKindLook`, one for each kind of the content (`MakeKindLooks`): the view starts from the block that suits the kind and replaces it with the asset's mesh where there is one. Nothing in the scene names a base game kind except the blocks the base kinds are drawn as. Columns run along +X and rows along +Y, so north (-Y) is up the screen.

### Owners and status

- A store drawn as a mesh shows how full it is with a **gauge**: a green square on its top that grows with what it holds (a store drawn as a block grows itself). An empty one has none.
- Each building carries a small colored mark in its top left corner, the color of the player who built it (`FFactoryScene::Owners`, one list of marks per player, repeating after eight).
- A line of text shows who the local player is, the tick, how far the peers are known to agree and the number of buildings, in red if they stopped agreeing. See [Playtest](playtest.md).
- The same line says how the game feels: the frames a second, the ticks of the simulation a second against what the game is set to (a lockstep game runs at the pace of its slowest peer, so fewer than set means a peer is stalling the rest), and how long the last placement took from the click to the structure standing in this window (not counting a click that was refused). A long time there with the ticks at the set rate is the input delay; with fewer ticks than set, it is a peer that is slow.

### Pending placements

A click is only a command in the queue, which runs on every peer the input delay later (`FLockstepClient::GetNextIssue()` after the command is queued is the tick it runs at). To show the player their own click at once the view keeps each placement it queued as a pending one (`DFSimView::FPendingPlacements`, `DFSimPendingPlacements.h`: where, which kind, which way and the tick it runs) and draws it as a ghost in a blue tint of its own (one mesh each, made as there are placements, so a line of belts clicked quickly shows each). It is dropped as soon as the simulation has run past that tick (`Settle`): built, and the structure is drawn in its place, or refused (taken since, no ore), and nothing is. A click that the simulation would refuse when it is made (`CheckPlace`) is not shown at all. The list is local to the view: nothing of it is simulated, saved or sent, and no more than 64 are kept. Test: `DFSim.FactoryRuntime.View.Pending` (the list; from a real client with an input delay of 1, 3 and 5 the structure stands exactly when the pending placement is dropped, and a refused command leaves neither). The ghost's look in a running game has not been seen.

### Trying it

Run a listen server with a rendering editor or game, for example:

```
UnrealEditor.exe <project> /Engine/Maps/Entry?listen -game -DFSimSmoke -DFSimFactory -DFSimLate -DFSimView
```

That hosts the factory smoke game alone and draws it in first person, with the ghost on the tile the player faces. Add `-DFSimShot=<file.png>` to save a screenshot after 250 ticks.

### The terrain in the view

The ground is drawn at its heights. A level is a tile tall, so the ground of a map baked on a hill is a hill (`DFSimView::GroundHeightAt` is the height at a point, interpolated between the lattice points the cells sit on):

- **Slabs.** The ground and ore slab of a cell is at the average of the cell's four corners and tilted to the way the cell rises along +X and +Y, so a ramp is a ramp and flat ground is as flat as before.
- **Structures.** A structure stands on the lowest ground under its footprint (`BoxBase`), which is the ground's level where the footprint is flat, as it has to be. Its arrow, items, gauge and owner mark go up with it. The scene looks for the structure on a cell at that level, not at 0, which is where the simulation keeps a structure on a hill.
- **The eye** keeps its height above the ground it walks on, and the cursor and ghost sit on the tile they are over (the ghost is raised by `BoxBase` as well).
- **Picking.** The ray from the crosshair or the mouse is marched along the terrain (`RayToTerrain`, `AimTile` with a terrain), so the tile picked is the one drawn under it and a hill hides what is behind it. The flat-plane functions are as they were, for flat maps and the smoke runs.
- **Commands.** A click places at the level of the ground under the footprint (`PlacementLevel`) and removes at the level of the ground of the cell (`GroundLevelAt`), as the simulation names the level it means. On a ramp that level is the lowest point, which the simulation refuses as `NotFlat`, so the ghost is red.
- **Structures on surfaces.** Every structure is drawn where it stands, on the ground or on the surface of another one: the scene goes through the structures (not the cells) and a box stands on the higher of its own level and the ground under it (`BoxBase`), so a chest on a floor is a tile higher than one on the ground. What the player aims at is found by `AimAt`, which meets the boxes of the structures as boxes (their tops and their sides) as well as the ground, and takes the nearest, so a structure hides the ground behind it. It answers with the cell, the structure that is there (named by its corner and level, which is how a Remove command names it, so right-click takes down the one under the crosshair at whatever level it is) and, when the ray lands on the top of a structure whose kind has a surface, the level to build at, so a click there sends a Place command on that surface; anywhere else a click builds on the ground at its level, as before. The ghost and the cursor frame follow it up onto the surface. The bot builds at the ground level of each cell, as the view does, so it plays a hilly map (it used to place at level 0, which the simulation refuses on a plateau).
- **Belts that hang and inclines.** What a click builds is placed at a level (`PlaceLevelAt`): the surface that is aimed at, or else the ground's, and for a kind that may hang the first level above the ground where the simulation takes it, so that a belt aimed at on the ground past the top of an incline goes up to the level the incline hands on at (and a ghost and the frame follow it there); anywhere it is not held, a click builds on the ground as before. A kind with an input port at one level and its output at another is a slope, and what it carries is drawn along it: the item at half the rise, the arrow at the height of the slope at the front. The sample mod's inclines have a wedge mesh of their own (`DFSimBaseMeshes::SetUpInclineMesh`).
- **Tests.** `DFSim.FactoryRuntime.View.Incline` (the level a click places a belt at past the top of an incline, before its foot and far away, a chest that cannot hang and a surface that is aimed at, the belts built there, and the item on the incline drawn at the middle of the slope) and `DFSim.FactoryRuntime.View.Surface` (a floor and a chest on it drawn once each and a tile apart, aimed at from above and from the side: the floor's top is a surface, the chest is the structure to take down at its level and not a surface, bare ground, out of reach and into the sky, and commands made from what is aimed at are done) and `DFSim.FactoryRuntime.View.BotTerrain` (a bot on a map whose only ore is on a plateau builds there and nowhere at the wrong level).
- **Not done.** The view has not been looked at in a game with a surface (the base game's floor is what puts a structure above the ground in a session), and the top-down camera is at a fixed height (30 tiles), so a hill higher than that would hide it. The test of the ground is `DFSim.FactoryRuntime.View.Terrain`.

## Building

The same actor is where the local player builds.

- **Walking and looking.** In first person **W**, **A**, **S** and **D** walk (6 tiles a second, two keys at once no faster, the edge of the grid stops the player) and the mouse turns the view. Where the player stands and looks is local to the peer: it is not in the simulation, the hash or a snapshot, and no peer sees it. **Tab** looks down on the grid from above instead and back, with the mouse free to pick.
- **Picking.** The crosshair in the middle of the screen picks the tile it points at, up to 14 tiles away (from above, the mouse picks): a yellow frame with a line on the side the building would face marks it.
- **Large structures.** A structure that fills several cells is drawn once, on the cell of its box with the lowest column and row, over the whole box: a block covers the box (the kind's share of it), a mesh is stretched along and across the way it faces to the kind's width and depth, and the height scales with the kind's height in cells, so a mesh of a large kind is made to the size of its box and not of a tile. The arrow sits a third of a tile in from the front edge of the box, and the mark of the owner on the box's top left corner. A one-cell structure is drawn exactly as before. `DFSim.FactoryRuntime.View.Boxes` covers the transforms.
- **The ghost.** The selected structure is drawn on the picked tile as a see-through copy (over its whole box, with the picked tile as the box's lowest column and row), turned the way it would face, **green** where the simulation would let it be built and **red** where it would refuse (a tile that is taken, a miner off the ore). It asks `FFactorySimulation::CheckPlace`, the same check `Place` makes before it builds, so the ghost shows what the command will be allowed to do; the state can still change before the command runs, as others' commands run first, and then the click is refused alike on every peer. A kind with no mesh gets a block of its size.
- **Choosing.** **1** to **9** select the first nine kinds of the content (belt, miner, furnace, chest and assembler in the base game, named after their assets), and **R** turns the selection a quarter clockwise. The selection is shown at the top of the screen.
- **Acting.** The left button places the selection and the right button takes down what stands on the tile.
- **Nothing changes at once.** A click is only queued with `UDFSimSubsystem::QueueCommand` as a `Place` or `Remove` command. Nothing changes until the lockstep layer runs it on every peer at the same tick, so a click on a tile someone else just built is refused alike everywhere.

### Input as plain functions

What the devices mean is plain functions in `DFSimFactoryInput.h`, tested without a window (`DFSim.FactoryRuntime.View.Input`: rays to the ground, the tile under a point and its edges, the tile the crosshair aims at and its reach, walking, the quarter turns, the commands run through a simulation including who owns the result, the cursor's corners and facing line); where the ghost goes is `DFSimView::GhostTransform` (`DFSimFactoryScene.h`), made from the same place, size and turn as the built structure's transform:

- `RayToGround`, `TileAt`, `AimTile`, `Walked`, `ClampedPitch`, `Rotated`;
- `PlaceCommand`, `RemoveCommand`;
- `TileCorners`, `FacingLine`.

### The cursor

The frame and the crosshair are drawn on the screen's canvas, after the scene, not as meshes: the temporal anti-aliasing smears anything that jumps between frames, which would leave a ghost behind a cursor following the mouse. (The ghost of the structure is a mesh and moves a tile at a time, as the structures do.)

`-DFSimPick` starts the view from above and checks the picking without a mouse: the middle of four tiles, as the window frames them, must pick those tiles, and the cursor sits on tile 16, 16 for the screenshot.
