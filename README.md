# DFSim

Deterministic lockstep simulation core for a cross-platform, co-op factory game. Unreal Engine plugin.

## Layout

| Module | Depends on | Holds |
| --- | --- | --- |
| `DFSimCore` | `Core` only | The simulation: plain C++ state, fixed-point math, the owned RNG, state hashing, the replay format and runner. No `UObject`s, no floats. |

Later modules (not created yet): `DFSim` for the engine side (a subsystem that drives the sim from a fixed accumulator, rendering, networking transport).

## Rules for `DFSimCore`

- Integers and `FFixed` (Q16.16) only. No `float`, `double`, libm or `FMath`.
- No `TMap`/`TSet`, `GetTypeHash`, wall-clock time or engine RNG.
- Fixed-width types only (`int32`, `uint64`), never `long` or `size_t`.
- Hash and serialize field by field, never struct memory.

`python Scripts/CheckSimPurity.py` enforces most of this and exits 1 with the offences.

## Tests

Automation tests live in `Source/DFSimCore/Private/Tests` under the `DFSim.Core` filter and use golden values from the reference implementations, so a platform that diverges fails.

## Replays and cross-platform checks

A replay (`Replay/Replay.h`) is the seed, the commands of every tick and a state checksum every N ticks, in an explicit little-endian, versioned byte format. `RunReplay` feeds it to any simulation that provides `Step(const FCommand*, int32)` and `Hash()`. `Testing/ToySim.h` is a placeholder simulation that exercises the same machinery until the real one exists; changing its rules changes every golden checksum.

`python Scripts/CompareReplayChecksums.py` builds `Tools/ReplayTool` outside Unreal with every compiler it finds (MSVC, clang-cl, clang++, g++, at several optimization levels), records seeded games with each and requires byte-identical output, equal to `Tools/ReplayTool/golden.txt`. It also has each build verify a replay saved by the first one. Run it on every platform you ship on; `--update-golden` rewrites the golden file, only for an intentional change to the simulation rules.
