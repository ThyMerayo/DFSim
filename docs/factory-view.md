# Viewing and building

Drawing the running factory and letting the local player build in it. Everything here lives in `DFSimFactoryRuntime` and only reads the simulation or queues commands, so it can never change what is simulated. Back to the [README](../README.md).

## Contents

- [Viewing the factory](#viewing-the-factory)
- [Building with the mouse](#building-with-the-mouse)

## Viewing the factory

### The view actor

`ADFSimFactoryView` (`DFSimFactoryView.h`) draws the running session's factory from above with the engine's basic cubes, one instanced mesh per layer:

- ground and ore;
- belts, with an arrow on each building showing which way it faces;
- miners, furnaces, assemblers and chests (taller as they fill);
- the ore, plates and gears travelling on belts.

It spawns or sits in a level and makes itself the local player's view with an orthographic top-down camera. It brings its own lights and fixed exposure for levels that have none, and redraws whenever the simulation has run a tick. It only reads the simulation (`GetSimulation()`), never writes it, so what is on screen can never change what is simulated.

### The scene

What is drawn is worked out separately from drawing. `DFSimView::BuildFactoryScene` (`DFSimFactoryScene.h`) turns the simulation into plain transforms per layer, a function of the state alone, so it is tested without rendering (`DFSim.FactoryRuntime.View.Scene`: counts per layer, arrow directions, item positions, tile-size scaling, removal). Columns run along +X and rows along +Y, so north (-Y) is up the screen.

### Owners and status

- Each building carries a small colored mark in its top left corner, the color of the player who built it (`FFactoryScene::Owners`, one list of marks per player, repeating after eight).
- A line of text shows who the local player is, the tick, how far the peers are known to agree and the number of buildings, in red if they stopped agreeing. See [Playtest](playtest.md).

### Trying it

Run a listen server with a rendering editor or game, for example:

```
UnrealEditor.exe <project> /Engine/Maps/Entry?listen -game -DFSimSmoke -DFSimFactory -DFSimLate -DFSimView
```

That hosts the factory smoke game alone and draws it. Add `-DFSimShot=<file.png>` to save a screenshot after 250 ticks.

## Building with the mouse

The same actor is where the local player builds.

- **Picking.** The mouse picks a tile: a yellow frame with a block on the side the building would face follows it.
- **Choosing.** **1** to **5** select belt, miner, furnace, chest or assembler, and **R** turns the selection a quarter clockwise. The selection is shown at the top of the screen.
- **Acting.** The left button places the selection and the right button takes down what stands on the tile.
- **Nothing changes at once.** A click is only queued with `UDFSimSubsystem::QueueCommand` as a `Place` or `Remove` command. Nothing changes until the lockstep layer runs it on every peer at the same tick, so a click on a tile someone else just built is refused alike everywhere.

### Input as plain functions

What the devices mean is plain functions in `DFSimFactoryInput.h`, tested without a window (`DFSim.FactoryRuntime.View.Input`: rays to the ground, the tile under a point and its edges, the quarter turns, the commands run through a simulation including who owns the result, the cursor's corners and facing line):

- `RayToGround`, `TileAt`, `Rotated`;
- `PlaceCommand`, `RemoveCommand`;
- `TileCorners`, `FacingLine`.

### The cursor

The cursor is drawn on the screen's canvas, after the scene, not as meshes: the temporal anti-aliasing smears anything that jumps between frames, which would leave a ghost behind a cursor following the mouse.

`-DFSimPick` with the view checks the picking without a mouse: the middle of four tiles, as the window frames them, must pick those tiles, and the cursor sits on tile 16, 16 for the screenshot.
