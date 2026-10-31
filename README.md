# DFSim

Deterministic lockstep simulation core for a cross-platform, co-op factory game. Unreal Engine plugin.

## Layout

| Module | Depends on | Holds |
| --- | --- | --- |
| `DFSimCore` | `Core` only | The simulation: plain C++ state, fixed-point math, the owned RNG, state hashing, the replay format and runner, the lockstep input queue, desync detection, the lockstep client. No `UObject`s, no floats. |
| `DFSimRuntime` | `DFSimCore`, `Engine` | The Unreal side: a world subsystem that drives a lockstep client from the game's frames, the transport interface, an in-process loopback network, the listen-server relay and a view of the factory. |

Still to come: more recipes and machines, art beyond basic shapes.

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

`python Scripts/CompareReplayChecksums.py` builds `Tools/ReplayTool` outside Unreal with every compiler it finds (MSVC, clang-cl, clang++, g++, at several optimization levels), records seeded games and plays lockstep games with each and requires byte-identical output, equal to `Tools/ReplayTool/golden.txt`. It also has each build verify a replay saved by the first one. Run it on every platform you ship on; `--update-golden` rewrites the golden file, only for an intentional change to the simulation rules.

## Lockstep queue

`Lockstep/LockstepQueue.h` is the tick barrier, a plain data structure with no transport attached. Every player sends exactly one packet per tick, possibly with no commands, so a missing packet is never mistaken for "did nothing". A tick runs only when the packets of all players are present: `Submit` stores a packet (rejecting late, too-far-ahead, unknown-player, duplicate and conflicting ones), `PopTick` returns the next tick's commands ordered by player and then by submission order, never by arrival order. A command issued at tick T is scheduled for `T + InputDelay`; the first `InputDelay` ticks start out empty so nobody stalls at the start. The queue stamps the tick and player into the commands it stores, so the transport only reports who sent a packet and for which tick.

`Replay/ReplayRecorder.h` turns the ticks the queue pops into an `FReplay`. `Testing/LockstepSession.h` plays a whole game between several clients, each with its own queue, simulation and recorder, over a simulated network where packets overtake each other; `ReplayTool lockstep` runs it standalone, so the cross-compiler comparison covers the queue too.

## Desync detection

Every `ChecksumInterval` ticks each peer broadcasts an `FChecksumMessage` (player, tick count, hash; little-endian, `Lockstep/DesyncDetector.h`) and feeds every one it has, its own included, to an `FDesyncDetector`. Checkpoints are judged in order, so the report always names the earliest disagreement however the messages arrived: `TickCount` is the first checkpoint that differs and `LastVerifiedTick` the last one that agreed, so the divergence is in between. A checkpoint is decided when all hashes are in, or as soon as two differ; the report is then refined as the remaining hashes arrive, and `Suspects` lists the players that differ from a strict majority (empty with two peers or an even split). `VerifiedTick` is how far every peer is known to agree. The detector does not stop anything: halting, showing the report and saving the replay is up to the caller. The memory is a fixed window of checkpoints.

`ReplayTool lockstep ... <faultClient> <faultTick>` breaks one client's simulation on purpose and checks that every client finds the same desync, so the comparison covers the detector on every compiler.

## Wire messages

What peers send is fixed byte by byte, little-endian, so every platform and compiler reads what any other wrote. Every message starts with an `FMessageHeader` (`Lockstep/MessageHeader.h`): one byte of protocol version and one of message type; a receiver refuses another version or an unknown type, and the version is bumped whenever a layout changes. Two messages exist:

- `FInputMessage` (`Lockstep/InputMessage.h`): player, tick and command count, then each command's type and four arguments, 18 bytes per command. The player and tick are written once, and the parsed commands are stamped with them, ready for `FLockstepQueue::Submit`. A message may carry at most 256 commands. An empty message is valid and still counts: it says the player did nothing.
- `FChecksumMessage` (`Lockstep/DesyncDetector.h`): player, tick count and hash.

`Read` is strict: truncated bytes, trailing bytes, a count that disagrees with the bytes there are, or more commands than allowed are refused, and the count is checked before anything is allocated. The transport has to make sure the player in a message is the player it really came from, because the queue and the detector believe it.

The lockstep session harness sends all its traffic as these bytes and parses them on arrival, and `ReplayTool lockstep` prints how many bytes crossed the wire and their hash, so the formats are covered by the cross-compiler comparison.

## Lockstep client and Unreal subsystem

`FLockstepClient` (`Lockstep/LockstepClient.h`) is one peer of a game, built from the pieces above and independent of the engine and the network. Each frame the caller queues the local player's commands, calls `Advance(ElapsedMicros, Outgoing)` and sends every message in `Outgoing` to every other peer, and passes each message that arrives to `Receive(From, Bytes)`. The client sends one input message per tick and a checksum every `ChecksumInterval` ticks, runs the ticks the inputs of all players allow, records the replay, and when the checksums disagree it stops simulating and keeps the state, the replay and the report. `Receive` takes the sender from the connection, never from the message, and refuses a message that names another player (`WrongSender`), so the caveat of the wire format is enforced there.

Real time only decides when a tick runs. `FTickClock` (`Lockstep/TickClock.h`) turns elapsed microseconds into ticks with integers: 60 ticks per second is exactly 60, with no drift for rates that do not divide a second. It keeps at most `MaxCatchUp` ticks pending and drops the rest of the time, so a hitch or a wait for a slow peer never turns into a burst of ticks.

`UDFSimSubsystem` (`DFSimRuntime`) is the world subsystem around the client. The game calls `StartSession` with the config, its `ISimulation` and an `IDFSimTransport`, then `QueueCommand` for its player; the subsystem advances the session every frame (`AdvanceSession` does the same from a custom loop or a test), sends what the client produces through the transport and fires `OnDesync` once with the report. The transport must be reliable, may reorder and duplicate, and calls `ReceiveMessage(From, Bytes)` with the player taken from its connection. `FDFSimLoopbackNetwork` connects several subsystems inside one process for tests and local experiments.

Tests: `DFSim.Core.Client.*` (clock, peers over a reordering network, waiting for a stalled peer, desync, message refusals) and `DFSim.Runtime.Subsystem.*` (sessions over the loopback network, desync notification).

## Listen-server relay

For a co-op game one player hosts and the others connect the usual way, so it runs over whatever the engine connects over (platform sessions, NAT traversal) on every platform. The host is player 0 and relays: every peer sends its messages to the host, which hands them to all the others. `FDFSimRelay` is that hub as plain C++. Besides routing it keeps one peer from harming the rest: the player in a message must be the player whose connection it arrived on, so nobody speaks for somebody else, and oversized or malformed messages (`MaxMessageSize`, protocol header) are dropped. Clients also verify the sender again in `FLockstepClient::Receive`.

`UDFSimNetworkSubsystem` wires it into a world. On every peer set the simulation factory (`SetSimulationFactory`); on the host, which must be a listen server and plays, call `HostSession(FDFSimSessionParams)`. For each player who joins the host spawns an `ADFSimLink`, a replicated actor owned by that player's controller whose reliable RPCs carry the messages on that player's connection. When `PlayerCount` players have joined, every peer is told to start with the same parameters (rate, input delay, checksum interval, seed) and the host starts too; each peer then queues commands on its `UDFSimSubsystem`. Dedicated servers are not supported yet.

Tests: `DFSim.Runtime.Relay.*` cover the routing and refusals of the relay and the session parameters. The link and the subsystem need real processes: `python Scripts/RunListenServerSmoke.py --engine <engine dir> --project <.uproject>` starts a listen server and a client (`-DFSimSmoke`, handled by `DFSimSmoke.cpp`, not in shipping builds), plays 300 ticks of the toy simulation with commands from both and checks that they reach the tick, neither halted and the early checksum and commands are identical. Build the editor target first.

## Snapshots

A simulation can write its whole state and read it back: `ISimulation::Save`, `Load`, `GetTick` and `Hash` (`Lockstep/Simulation.h`). The state includes the random number generators, so a simulation restored from a snapshot goes on exactly as the original would. `Load` never trusts its bytes: truncated or impossible state is refused and leaves the simulation as it was.

`FSnapshot` (`Snapshot/Snapshot.h`) wraps those bytes with the simulation version, the tick and the hash the simulation had, in an explicit little-endian format like the replay's (`DFSN`, versioned, strict `Read`, the state size checked against the bytes left and a limit before anything is allocated). `Capture(Sim, SimVersion)` takes one; `Restore(FreshSim, SimVersion)` loads it into a fresh simulation and checks that it is the captured state, the same tick and the same hash, so a state that loads but differs, on whatever platform, is caught. A simulation that failed to restore must be discarded.

`RunReplay` takes a start and an end tick, so a replay can be played from a snapshot: its first checksum is `Replay.Checksums[StartTick / ChecksumInterval]`. `ReplayTool snapshot` records a game, snapshots the simulation partway, restores the bytes into another simulation and checks that the rest of the game gives the checksums of the full run; its output, snapshot bytes and hash included, is in `golden.txt` and compared across compilers.

The toy simulation and the factory simulation implement all of it, and both have the same tests: a snapshot taken anywhere must restore to the same hash and play on identically.

## Late join, rejoin and empty seats

The game has `PlayerCount` seats and starts when `MinPlayers` of them are taken (zero: all). Lockstep needs every seat's input every tick, so for a seat nobody plays, one that is empty at the start or whose player left, the host sends the empty input in its name (`FDFSimRelay::ProxyEmpty`, from the tick after the last one the seat sent): the game does not wait, and a leaving player no longer stalls the others. The checksums do not wait either: `FDesyncDetector::SetActive` marks a seat as not played, so a checkpoint is decided by the hashes of those who play, and a hash from an empty seat that does arrive is still compared.

A player who connects while the game runs, or comes back, takes the lowest empty seat. The host sends an `FLateJoinBundle` (`Snapshot/LateJoinBundle.h`): the seat, the first tick the player must send input for, who plays which seat, an `FSnapshot` of its own simulation between ticks, and the messages the relay passed on for that tick and later (the relay remembers them from the host's tick on). The bundle goes in 16 KiB chunks, four a frame, so a big snapshot cannot overrun the connection's reliable buffer (`FBlobAssembler` puts it together and refuses anything out of order, past the announced size or over the limit), and everything else for that peer waits in order until it is complete. The new client starts at the snapshot's tick (`FLateJoin`: queue, detector and `NextIssue` start there), catches up with the messages, and from then is level with the others. It has no replay from tick zero: the host's replay is the record of the game.

`Scripts/RunListenServerSmoke.py --late` checks this over real processes (add `--factory` to play the factory simulation): the host starts alone (`MinPlayers` 1), a client connects about 25 seconds later and joins the game in progress, and both play to tick 1500 with their detectors verifying each other's hashes. Tests: `DFSim.Core.LateJoin.*` (late start of queue and detector, active seats, chunks, bundle format and rejections) and `DFSim.Runtime.LateJoin.*` / `Relay.Seats` (a whole game in one process through the relay: a third player joins through the bytes and chunks, plays a command, a player leaves).

## The factory simulation

`FFactorySimulation` (`Factory/FactorySimulation.h`) is the game itself, built up in steps. So far it is the world, the rules of building and the flow of items from miners along belts into chests and furnaces, and the furnace that turns ore into plates; more machines and recipes come next.

The world is a grid of `Width` by `Height` tiles addressed by column and row, all integers, so there is nothing to round. Each tile has terrain (whether there is ore under it, laid out from the seed as a few diamond-shaped deposits) and what stands on it: nothing, belt, miner, furnace or chest, with the way it faces and the player who built it. Two commands exist (`EFactoryCommand`): `Place` (X, Y, building, direction) and `Remove` (X, Y). A command is refused, leaving the world as it was, when it is off the map, names a building or direction that does not exist, lands on a taken tile, puts a miner where there is no ore, takes down an empty tile or is unknown; the result is an `EFactoryResult`, and `Step` counts the refusals in the state, so a peer that refuses differently diverges at the next checkpoint. Commands run in the order the lockstep layer agreed on, and every tick advances the clock, with commands or without.

A tick carries out the commands, then moves items, lets miners produce and furnaces smelt. Every `MoveInterval` (4) ticks each belt hands its item to the tile it faces, a belt holding nothing or a chest with room; every `MineInterval` (16) ticks each miner puts one ore on the tile it faces under the same condition, or skips the turn. Whether a belt is free is judged as the move begins, so a full line does not shift as one: only the head leaves and the gap travels back. Where several belts face one free belt the lowest tile index goes first. A furnace takes ore only (up to `FurnaceInputMax`), starts a batch when it has ore and room for the plate, makes one plate in `SmeltTicks` (32) ticks and passes plates on to the tile it faces in the same moves as the belts; with nowhere to send them it fills up to `FurnaceOutputMax` and stops, and the belts behind it back up. A chest takes any item and counts ore and plates apart (up to `MaxStored` each); the simulation also counts what miners put out, what chests took in and what furnaces made, and nothing is created or lost on the way except by taking a belt or chest down. `Inject` puts an item on a belt without a command, for tests and tools only.

Everything is saved, hashed and snapshotted, and `Load` rejects a state that could not have been saved: unknown buildings, directions or items, a miner on bare ground, an item off a belt, stock outside a chest, furnace state outside a furnace, an overfull chest or furnace, a batch finished but not collected, an empty tile with an owner or a facing, a world of another size. One state has one byte sequence. When the layout, the rules or the format change, `FFactorySimulation::Version` goes up.

`ReplayTool factory` records a random game of building and removing (aimed past the edges and at taken tiles on purpose, so refusals are part of it), snapshots the world partway, restores the bytes into another simulation and checks the rest of the game against the full run. Its output is in `golden.txt` and compared across the six builds. The factory runs on the lockstep layer like any `ISimulation`: build `FFactorySimulation` from the session seed in the factory function and queue `FCommand`s of type `EFactoryCommand`. The lockstep layer stamps who sent each command, so a building's owner is the player who asked. `Scripts/RunListenServerSmoke.py --factory` plays it over two real processes: both players keep building a miner, belt, furnace, belt and chest line, whoever's command comes first in the agreed order winning and the other's being refused alike on both; both must end with the same checksums, five buildings and ore mined, smelted and stored. With `--late` the client joins the running factory through a snapshot.

Tests: `DFSim.Runtime.Factory.Game` (three players build the line in turns through the loopback network, one duplicate is refused alike by all, the hashes agree and the owners are the players who asked), `DFSim.Core.Factory.World` (the seeded terrain), `Rules` (every result of building and removing), `Flow` (a line from miner to chest tick by tick, a backed-up line, a full line, two belts into one, a full chest), `Furnace` (ore to plate to chest tick by tick, plates refused, a furnace that fills up, a miner feeding one directly) and `Save` (play in two halves through a snapshot, and every way `Load` refuses).

## Viewing the factory

`ADFSimFactoryView` (`DFSimFactoryView.h`) draws the running session's factory from above with the engine's basic cubes, one instanced mesh per layer: ground, ore, belts, an arrow on each building showing which way it faces, miners, furnaces, chests (taller as they fill) and the ore and plates travelling on belts. It spawns or sits in a level, makes itself the local player's view with an orthographic top-down camera, brings its own lights and fixed exposure for levels that have none, and redraws whenever the simulation has run a tick. It only reads the simulation (`GetSimulation()`), never writes it, so what is on screen can never change what is simulated.

What is drawn is worked out separately from drawing: `DFSimView::BuildFactoryScene` (`DFSimFactoryScene.h`) turns the simulation into plain transforms per layer, a function of the state alone, so it is tested without rendering (`DFSim.Runtime.View.Scene`: counts per layer, arrow directions, item positions, tile-size scaling, removal). Columns run along +X and rows along +Y, so north (-Y) is up the screen.

To see it: run a listen server with a rendering editor or game, for example `UnrealEditor.exe <project> /Engine/Maps/Entry?listen -game -DFSimSmoke -DFSimFactory -DFSimLate -DFSimView`, which hosts the factory smoke game alone and draws it; add `-DFSimShot=<file.png>` to save a screenshot after 250 ticks.

## Building with the mouse

The same actor is where the local player builds. The mouse picks a tile (a yellow frame with a block on the side the building would face follows it), **1** to **4** select belt, miner, furnace or chest, **R** turns the selection a quarter clockwise, the left button places it and the right button takes down what stands on the tile; the selection is shown at the top of the screen. A click is only queued with `UDFSimSubsystem::QueueCommand` as a `Place` or `Remove` command: nothing changes until the lockstep layer runs it on every peer at the same tick, so a click on a tile someone else just built is refused alike everywhere.

What the devices mean is plain functions in `DFSimFactoryInput.h`, tested without a window (`DFSim.Runtime.View.Input`: rays to the ground, the tile under a point and its edges, the quarter turns, the commands run through a simulation including who owns the result, the cursor's corners and facing line): `RayToGround`, `TileAt`, `Rotated`, `PlaceCommand`, `RemoveCommand`, `TileCorners` and `FacingLine`. The cursor is drawn on the screen's canvas, after the scene, not as meshes: the temporal anti-aliasing smears anything that jumps between frames, which would leave a ghost behind a cursor following the mouse. `-DFSimPick` with the view checks the picking without a mouse: the middle of four tiles, as the window frames them, must pick those tiles, and the cursor sits on tile 16, 16 for the screenshot.
