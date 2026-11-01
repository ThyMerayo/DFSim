# Budgets

The first measurement for the plan in [Requirements and scale](requirements.md): what 1,000,000 structures cost in time and memory on a slow core, from a throwaway synthetic benchmark. It is a first estimate to set targets with, not a proof: see "What this does not tell" before relying on a number.

## How it was measured

`Scripts/BudgetBench.cpp` is a standalone program (no Unreal, one thread, `clang++ -O2`) that builds 1,000,000 records of 44 bytes (position, kind, rotation, owner, support, next, generation and a few words of state, which is about what the planned state holds) and times the kinds of work the simulation would do on them. It is not part of the plugin and is not the real design: the belt step is simplified and there is no definitions table, effects or support check. Build and run:

```
clang++ -O2 -std=c++17 Scripts/BudgetBench.cpp -o BudgetBench.exe
BudgetBench.exe [--entities N] [--noise THREADS] [--runs N]
```

No console dev kit was at hand, so three settings on one PC (Core i5-13600KF) stand in for the targets, each the median of 7 runs:

- **P-core**: pinned to one fast core. The comparison point, not a target.
- **E-core**: pinned to one efficiency core. Its speed per clock is in the range of a PS5 or Xbox core, which is a guess, not a measurement.
- **E-core, busy**: the same on a machine whose other cores stream through memory (6 threads, 32 MiB each), to stand in for a console whose cores and GPU share one memory. Pessimistic on purpose.

Ids are either in building order or shuffled (what a world built over hours, with removals, looks like); shuffled costs about 1.5 to 2 times more and is the number to plan with.

## Results (shuffled ids, 1,000,000 structures)

| | P-core | E-core | E-core, busy |
|---|---|---|---|
| Memory: records + spatial index | 46 MiB (48 bytes per structure) | same | same |
| Tick, 10,000 active structures | 0.10 ms | 0.23 ms | 0.25 ms |
| Tick, 100,000 active | 1.1 ms | 2.4 ms | 5.9 ms |
| Tick, 250,000 active | 4.3 ms | 8.3 ms | 15 ms |
| Tick, all 1,000,000 active | 14 ms | 22 ms | 55 ms |
| Hash of all 1,000,000 from scratch | 5.9 ms | 13 ms | 39 ms |
| Incremental hash, 10,000 changed | 0.14 ms | 0.27 ms | 0.29 ms |
| Incremental hash, 100,000 changed | 1.5 ms | 2.8 ms | 14 ms |
| Snapshot: 38 MiB raw, read and rebuild the chunk index | 6 ms | 13 ms | 48 ms |
| Snapshot: validation of a loaded one | 11 ms | 17 ms | 51 ms |
| Placement command (overlap test against its chunk) | 2.2 us | 3.8 us | 7.1 us |
| Removal search using its whole 10,000-piece budget | 0.8 ms | 0.9 ms | 2.6 ms |

The active-set rows read 10 to 17 ns per structure on a fast core and about 25 ns on an E-core, and 60 ns when the memory is busy: the work is memory bound, not compute bound.

The hash rows are with a prefetch of the entity eight steps ahead. Without it, 100,000 changed cost 85 ns each on the E-core (8 ms) and 300 ns each when busy (30 ms): the hash of an entity is long enough that the processor stops overlapping the cache misses of the next ones. The real code has to fetch ahead, or hash in a sorted or chunked order, from the start.

## Proposed targets

These follow from the numbers; the tick rate is yours to decide.

- **Tick rate 30 a second, 8 ms of simulation per tick on the slowest peer** (a quarter of the 33 ms the tick lasts, the rest for the game, the view and the network). Lower is still on the table: rendering interpolates, so the rate only sets how quickly a command shows.
- **At most 100,000 structures active in a tick.** That is 2.4 ms on the E-core and 5.9 ms when busy: inside the 8 ms, with the rest for commands and the hash. 250,000 only fits a fast, unloaded core. Staggering the updates (belts every few ticks, see the requirements) is what makes "active" smaller than "moving", so the count that matters is the work in one tick, not in the world.
- **Hash the changed structures at the checkpoint, not at every change.** The checkpoint walks the structures marked changed since the last one, with a prefetch; the cost is bounded by the active set, not by 1,000,000. Hashing all 1,000,000 (13 to 39 ms) is for loading and for a desync report, never for a tick.
- **Memory: about 50 MiB for the state and its index**, so the 64 MiB snapshot limit in the requirements has room, but a capture that copies everything (38 MiB raw) doubles it, which is the reason for chunked, shared captures. This is far below any target's memory.
- **Commands are cheap, the removal search is the one to bound.** A placement costs a few microseconds, so hundreds per tick are no problem. A removal that uses its whole 10,000-piece budget costs up to 2.6 ms busy, so the number of removal searches per tick has to be capped as well (a handful, in command order, the rest refused or deferred; to decide).
- **A snapshot of a full world is about 38 MiB before compression.** Reading it back and validating it takes up to 100 ms, once, while loading, so it is not a budget problem; sending it is (2,400 pieces of 16 KiB), which is why compression and sending the chunks near the camera first matter, and neither is measured here.

## What this does not tell

- **No console was measured.** An efficiency core on a desktop is not a PS5, an Xbox Series S or a Switch 2, and the memory behavior of a shared-memory console is only imitated. The Switch 2 (ARM, with far less memory bandwidth) may be two to three times slower than the E-core rows; if it stays in scope, the same program has to be built for it and run on a dev kit before the targets are final.
- **The compiler and flags differ.** `clang -O2` here, against Unreal's own build settings and each console's compiler.
- **The simulation is a stand-in.** The real tick has the definitions table, component dispatch, effects, the support rule and conduits; a cost of 25 ns per active structure is a floor for a behavior that reads one neighbor, not for all of them.
- **The snapshot writer is naive** (small appends to a vector), which is why the E-core write took 160 ms; the real writer is chunked. The read, the validation and the 38 MiB are the numbers to use. Compression was not measured at all.
- **The structures are laid out in runs of 64 belts**, spread evenly over the world. A world with dense clusters would have bigger chunks and a slower placement test; the biggest chunk here has 360 structures.
- **One machine, 7 runs**; the busy case in particular varies with whatever else the PC is doing.

Next, a check inside the engine on the real data layout once there is one (step 11 of the order of work), and a run on a dev kit.
