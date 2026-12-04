# DFSim

Deterministic lockstep simulation core for a cross-platform, co-op factory game. Unreal Engine plugin.

Every peer runs the same simulation from the same inputs, so only inputs cross the network. The simulation is plain integer C++ that gives byte-identical results on every compiler and platform; the Unreal side drives it, connects the players and draws it.

## Getting the source

The simulation is a git submodule, [DFSimLib](https://github.com/ThyMerayo/DFSimLib), at `Source/DFSimLib`. Clone with it:

```
git clone --recurse-submodules https://github.com/ThyMerayo/DFSim.git
```

In an existing clone, and after a pull that moves the submodule:

```
git submodule update --init
```

A change to the simulation is a pull request in DFSimLib, followed by one here that moves the submodule to it.

## Layout

`DFSimCore` and `DFSimFactory` are in `Source/DFSimLib`, the other modules directly in `Source`.

| Module | Depends on | Holds |
| --- | --- | --- |
| `DFSimCore` | `Core` only | The simulation: plain C++ state, fixed-point math, the owned RNG, state hashing, the replay format and runner, the lockstep input queue, desync detection, the lockstep client. No `UObject`s, no floats. |
| `DFSimFactory` | `DFSimCore` | The factory game's simulation: its world, content tables, rules and the replay generator for its tests. The same rules as `DFSimCore` apply: no `UObject`s, no floats. |
| `DFSimRuntime` | `DFSimCore`, `Engine` | The Unreal side any game needs: a world subsystem that drives a lockstep client from the game's frames, the transport interface, an in-process loopback network and the listen-server relay. It knows no game. |
| `DFSimFactoryRuntime` | `DFSimRuntime`, `DFSimFactory`, `Engine` | The Unreal side of the factory game: the Data Assets that define its items, recipes and structures and the compiler that turns them into the simulation's table, the first-person view with a ghost of what is being built, the bot, and the playtest and smoke entry points. |
| `DFSimFactoryEditor` | `DFSimFactoryRuntime`, editor only | The editor side of the content: the New Asset entries that give items and structures their ids, the commandlet that checks the content and the one that makes the base game's assets. |

`Scripts` holds the runs that need Unreal (listen-server smoke run, seats, playtest). The simulation's own checks (purity lint, cross-compiler comparison) are in `Source/DFSimLib/Scripts`, and the standalone program the comparison builds in `Source/DFSimLib/Tools/ReplayTool`.

## Documentation

| Page | Covers |
| --- | --- |
| [Determinism, tests and replays](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/determinism.md) | The rules `DFSimCore` and `DFSimFactory` follow and how they are enforced, the test layout, the replay format and the cross-platform comparison. |
| [The lockstep layer](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/lockstep.md) | The tick queue, desync detection, wire messages, the lockstep client and the Unreal subsystem. |
| [Networking](docs/networking.md) | The listen-server relay, late join, rejoin and empty seats. |
| [Snapshots](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/snapshots.md) | Saving and restoring a simulation's state. |
| [The factory simulation](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md) | The world, building rules, belts, miners, furnaces, assemblers and chests. |
| [Authoring content in Unreal](docs/content-assets.md) | The Data Assets for items, recipes and structures, the registry that gives their ids, the editor tools, validation and the cook check, packs and how the base game is made of them. |
| [Viewing and building](docs/factory-view.md) | The first-person view (and the one from above), building with the crosshair and the ghost. |
| [Playtest](docs/playtest.md) | Trying several clients against each other: the launcher, owner colors, bots, checking a run. |
| [Structure definitions](docs/structure-definitions.md) | How a kind of structure is defined (an editor asset baked to an integer table with permanent ids) and how kinds and placed structures are referred to. The tables of items and kinds and the machine component are built for the factory; the rest is design. |
| [Budgets](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/budgets.md) | What 1,000,000 structures cost in time and memory on a slow core, from a synthetic benchmark (`Source/DFSimLib/Scripts/BudgetBench.cpp`), and the targets that follow. |
| [Requirements and scale](docs/requirements.md) | What the simulation has to become (100+ structure kinds, a 4 km world, 1,000,000 structures, a 1 m grid, stacking), what is decided and what is open. Design only. |
| [Roadmap](docs/roadmap.md) | What is left to do, in one place: the next steps, the loose ends of what is built and what has not been verified yet. |

## Running things

Build the editor target of a project that has the plugin first.

- Tests: `UnrealEditor-Cmd.exe <project> "-ExecCmds=Automation RunTests DFSim; Quit" -unattended -nullrhi -nosplash "-TestExit=Automation Test Queue Empty" -stdout`
- Purity lint: `python Source/DFSimLib/Scripts/CheckSimPurity.py`
- Cross-compiler check: `python Source/DFSimLib/Scripts/CompareReplayChecksums.py` (`--update-golden` only for an intentional change to the simulation rules)
- Two-process game: `python Scripts/RunListenServerSmoke.py --engine <engine dir> --project <.uproject>`, with `--factory` and `--late` to play the factory and join late, and `--verbose` for the detailed log
- Seats that belong to players: `python Scripts/RunSeatSmoke.py --engine <engine dir> --project <.uproject>` (headless; see [Networking](docs/networking.md))
- Play with several windows: `python Scripts/RunPlaytest.py --engine <engine dir> --project <.uproject> --players 3 [--bots 2]`; see [Playtest](docs/playtest.md)
- See the factory: `UnrealEditor.exe <project> /Engine/Maps/Entry?listen -game -DFSimSmoke -DFSimFactory -DFSimLate -DFSimView`

## Logging

`DFSimRuntime` logs under two categories, so a game can be followed from its log:

- `LogDFSim`: one peer's session. It starting, stopping or joining in progress, seats changing, refused messages, a desync with every peer's hash.
- `LogDFSimNet`: hosting and connecting. Players connecting and leaving, the game starting, a game in progress being captured, sent in pieces and joined.

Three levels:

- `Log` (the default): each of these is one line.
- `Verbose`: the detail behind them (every command queued, the snapshot's tick and hash, each piece of a transfer, every seat change).
- `VeryVerbose`: what happens every tick or message (messages relayed, how far the peers are known to agree).

Turn them up in the console with `Log LogDFSim Verbose`, or on the command line with `-LogCmds="LogDFSim Verbose, LogDFSimNet Verbose"`. The categories are declared in `Private/DFSimLog.h`.

## Status

Done: the deterministic core, lockstep with desync detection, the listen-server relay, snapshots, late join, seats that belong to players, the factory simulation (belts, miners, furnaces, assemblers, chests; every structure an entity with a stable id), a first-person view with a ghost preview of what is built, a view from above, building with the mouse and a multi-window playtest with bots.

Still to come: more recipes and machines, art beyond basic shapes; the rest is in the [Roadmap](docs/roadmap.md). The plan for a much larger world on a 1 m grid is in [Requirements and scale](docs/requirements.md); only first versions of its entities and its tables of kinds and items are built.
