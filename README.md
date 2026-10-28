# DFSim

Deterministic lockstep simulation core for a cross-platform, co-op factory game. Unreal Engine plugin.

## Layout

| Module | Depends on | Holds |
| --- | --- | --- |
| `DFSimCore` | `Core` only | The simulation: plain C++ state, fixed-point math, the owned RNG, state hashing. No `UObject`s, no floats. |

Later modules (not created yet): `DFSim` for the engine side (a subsystem that drives the sim from a fixed accumulator, rendering, networking transport).

## Rules for `DFSimCore`

- Integers and `FFixed` (Q16.16) only. No `float`, `double`, libm or `FMath`.
- No `TMap`/`TSet`, `GetTypeHash`, wall-clock time or engine RNG.
- Fixed-width types only (`int32`, `uint64`), never `long` or `size_t`.
- Hash and serialize field by field, never struct memory.

`python Scripts/CheckSimPurity.py` enforces most of this and exits 1 with the offences.

## Tests

Automation tests live in `Source/DFSimCore/Private/Tests` under the `DFSim.Core` filter and use golden values from the reference implementations, so a platform that diverges fails.
