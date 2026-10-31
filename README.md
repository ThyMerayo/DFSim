# DFSim

Deterministic lockstep simulation core for a cross-platform, co-op factory game. Unreal Engine plugin.

Every peer runs the same simulation from the same inputs, so only inputs cross the network. The simulation is plain integer C++ that gives byte-identical results on every compiler and platform; the Unreal side drives it, connects the players and draws it.

## Layout

| Module | Depends on | Holds |
| --- | --- | --- |
| `DFSimCore` | `Core` only | The simulation: plain C++ state, fixed-point math, the owned RNG, state hashing, the replay format and runner, the lockstep input queue, desync detection, the lockstep client. No `UObject`s, no floats. |
| `DFSimRuntime` | `DFSimCore`, `Engine` | The Unreal side: a world subsystem that drives a lockstep client from the game's frames, the transport interface, an in-process loopback network, the listen-server relay and a view of the factory. |

`Scripts` holds the checks (purity lint, cross-compiler comparison, listen-server smoke run) and `Tools/ReplayTool` the standalone program the comparison builds.

## Documentation

| Page | Covers |
| --- | --- |
| [Determinism, tests and replays](docs/determinism.md) | The rules `DFSimCore` follows and how they are enforced, the test layout, the replay format and the cross-platform comparison. |
| [The lockstep layer](docs/lockstep.md) | The tick queue, desync detection, wire messages, the lockstep client and the Unreal subsystem. |
| [Networking](docs/networking.md) | The listen-server relay, late join, rejoin and empty seats. |
| [Snapshots](docs/snapshots.md) | Saving and restoring a simulation's state. |
| [The factory simulation](docs/factory-simulation.md) | The world, building rules, belts, miners, furnaces and chests. |
| [Viewing and building](docs/factory-view.md) | The top-down view and building with the mouse. |

## Running things

Build the editor target of a project that has the plugin first.

- Tests: `UnrealEditor-Cmd.exe <project> "-ExecCmds=Automation RunTests DFSim; Quit" -unattended -nullrhi -nosplash "-TestExit=Automation Test Queue Empty" -stdout`
- Purity lint: `python Scripts/CheckSimPurity.py`
- Cross-compiler check: `python Scripts/CompareReplayChecksums.py` (`--update-golden` only for an intentional change to the simulation rules)
- Two-process game: `python Scripts/RunListenServerSmoke.py --engine <engine dir> --project <.uproject>`, with `--factory` and `--late` to play the factory and join late
- See the factory: `UnrealEditor.exe <project> /Engine/Maps/Entry?listen -game -DFSimSmoke -DFSimFactory -DFSimLate -DFSimView`

## Status

Done: the deterministic core, lockstep with desync detection, the listen-server relay, snapshots, late join, the factory simulation (belts, miners, furnaces, chests), a top-down view and building with the mouse.

Still to come: more recipes and machines, art beyond basic shapes.
