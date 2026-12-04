# Networking: relay, late join and seats

How peers connect in a co-op game, and how a player joins or leaves a game in progress. It builds on the [lockstep layer](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/lockstep.md) and on [snapshots](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/snapshots.md). Back to the [README](../README.md).

## Contents

- [Listen-server relay](#listen-server-relay)
- [Late join, rejoin and empty seats](#late-join-rejoin-and-empty-seats)
- [Seats that belong to players](#seats-that-belong-to-players)

## Listen-server relay

For a co-op game one player hosts and the others connect the usual way, so it runs over whatever the engine connects over (platform sessions, NAT traversal) on every platform. The host is player 0 and relays: every peer sends its messages to the host, which hands them to all the others.

### The relay

`FDFSimRelay` is that hub as plain C++. Besides routing it keeps one peer from harming the rest:

- the player in a message must be the player whose connection it arrived on, so nobody speaks for somebody else;
- oversized or malformed messages (`MaxMessageSize`, protocol header) are dropped;
- clients also verify the sender again in `FLockstepClient::Receive`.

### The subsystem

`UDFSimNetworkSubsystem` wires the relay into a world.

1. On every peer, set the simulation factory (`SetSimulationFactory`).
2. On the host, which must be a listen server and plays, call `HostSession(FDFSimSessionParams)`.
3. For each player who joins, the host spawns an `ADFSimLink`: a replicated actor owned by that player's controller, whose reliable RPCs carry the messages on that player's connection.
4. When `PlayerCount` players have joined, every peer is told to start with the same parameters (rate, input delay, checksum interval, seed) and the host starts too.
5. Each peer then queues commands on its `UDFSimSubsystem`.

A game may name content that a peer lacks, such as the factory game's mods. A peer that has set `SetContentTransfer` asks the host for each piece it lacks (`ServerRequestContent` on its link) when the game starts or when it begins to join a game in progress, and the host sends it in the same paced chunks as a late join bundle (`ClientContentChunk`), only if its own game says it may be given (`FDFSimContentSupplier`) and it is at most `MaxContentSize` (64 MiB); otherwise it says so (`ClientContentRefused`). What a piece of content shows may name more content the peer needs (`FDFSimContentReceiver`'s `OutMore`: a mod's bundle names its art package), which the peer asks for in turn before it starts. The peer holds the messages and seat changes the host relays to it until it has everything, then starts its game and hands them over in order. What a piece of content is is the game's business: see [Fetching a mod](content-assets.md#fetching-a-mod).

Dedicated servers are not supported yet.

### Tests

- `DFSim.Runtime.Relay.*` cover the routing and refusals of the relay and the session parameters.
- The link and the subsystem need real processes. `python Scripts/RunListenServerSmoke.py --engine <engine dir> --project <.uproject>` starts a listen server and a client (`-DFSimSmoke`, handled by `DFSimSmoke.cpp`, not in shipping builds). It plays 300 ticks of the toy simulation with commands from both and checks that they reach the tick, neither halted, and the early checksum and commands are identical. Build the editor target first.

## Late join, rejoin and empty seats

### Seats and empty seats

The game has `PlayerCount` seats and starts when `MinPlayers` of them are taken (zero: all). Lockstep needs every seat's input every tick, so for a seat nobody plays the host sends the empty input in its name. That covers a seat that is empty at the start and one whose player left.

- The proxy is `FDFSimRelay::ProxyEmpty`, from the tick after the last one the seat sent.
- The game does not wait, and a leaving player no longer stalls the others.
- The checksums do not wait either: `FDesyncDetector::SetActive` marks a seat as not played, so a checkpoint is decided by the hashes of those who play. A hash from an empty seat that does arrive is still compared.

### Joining a game in progress

A player who connects while the game runs, or comes back, takes an empty seat: the one kept for them, or the lowest free one (see [seats that belong to players](#seats-that-belong-to-players)). The host sends an `FLateJoinBundle` (`Snapshot/LateJoinBundle.h`) with:

- the seat and the first tick the player must send input for;
- who plays which seat;
- an `FSnapshot` of its own simulation between ticks;
- the messages the relay passed on for that tick and later (the relay remembers them from the host's tick on).

The bundle goes in 16 KiB chunks, four a frame, so a big snapshot cannot overrun the connection's reliable buffer. `FBlobAssembler` puts it together and refuses anything out of order, past the announced size or over the limit, and everything else for that peer waits in order until it is complete.

The new client starts at the snapshot's tick (`FLateJoin`: queue, detector and `NextIssue` start there), catches up with the messages, and from then is level with the others. It has no replay from tick zero: the host's replay is the record of the game.

### The desync detector and late seats

A seat taken in a game in progress is announced to every peer together with the snapshot's tick. The desync detector (`FDesyncDetector::SetActive(Player, bActive, FromTick)`) does not wait for the new player's hash for any checkpoint before it: their first hash is for the first checkpoint after the snapshot.

Without that, a checkpoint still being collected when a player joined would wait forever for a hash they can never send. Verification would stall without any error, and a desync after it would go unnoticed. Several players joining one after another is what showed it; a single late joiner rarely hits it.

### Tests

- The session's parameters carry what a game needs every peer to have: `ContentPacks` (pack ids of the mods) `ContentHash` (the host's table) and `TerrainHash` (the terrain, 0 for the one the seed makes). The network subsystem does not read them; the game's simulation factory does, and returns nothing when the peer cannot build the host's game, in which case the peer does not start or join it and logs why (see [Mods in a session](content-assets.md#mods-in-a-session)).
- `Scripts/RunListenServerSmoke.py --late` checks this over real processes (add `--factory` to play the factory simulation). The host starts alone (`MinPlayers` 1), a client connects about 25 seconds later and joins the game in progress, and both play to tick 1500 with their detectors verifying each other's hashes.
- `DFSim.Core.LateJoin.*`: late start of queue and detector, active seats, chunks, bundle format and rejections.
- `DFSim.Runtime.LateJoin.*` and `Relay.Seats`: a whole game in one process through the relay, where a third player joins through the bytes and chunks, plays a command, and a player leaves.

## Seats that belong to players

A player who identifies themselves keeps their seat. The host keeps a ledger, `FDFSimSeatLedger` (plain C++), of which player each seat is kept for, and `UDFSimNetworkSubsystem` follows it when a player connects:

- A player who has a seat kept for them gets it back.
- A new player gets the lowest seat that is neither occupied nor kept for somebody else.
- When there is none, the player is refused: the host kicks them with the message "The game has no free seat for you", and logs why.
- A seat stays kept after its player leaves. The host plays it empty, as for any empty seat (see above), and nobody else is given it until the player comes back or the host releases it (`ReleaseSeat`; `NumKeptSeats` says how many are waiting).
- A player who connects with the id of a seat that is still occupied, because their old connection has not timed out yet, replaces it: the old connection is kicked.
- A player who sends no id is anonymous: they take whatever is free and keep nothing, as before the ledger. The host's seat, 0, is never assigned.

### The player id

- **Login option.** The id is `open <host>?DFSimId=<id>` (`DFSimIdentity::MakeJoinURL`), of 1 to 64 letters, digits, `-` or `_`. The host reads it from the connection's login URL and ignores anything else.
- **This installation's id.** `DFSimIdentity::GetLocalId` gives `-DFSimPlayerId=<id>` when given (to be several players on one machine, as the scripts do by putting the id in the URL). Otherwise it is a random one kept in the user's settings (`GameUserSettings.ini`, section `DFSim`) the first time it is asked for.
- **Not authentication.** Whoever sends an id is that player to the host, which is acceptable among friends. The ledger takes the id as an opaque string, so an authenticated identity from an online service can replace it by changing only where the host reads it from (`IdOf`).
- **Lifetime.** For now the ledger lasts as long as the hosted session. Writing it with the host's save, and a menu to release a seat, wait for there being a save and a menu.

### Tests

- `DFSim.Runtime.Seats.*` cover the ledger's rules (who gets which seat, kept and released seats, anonymous players, one seat per player), the id's checks and its trip through the login URL, and the relay seating a peer in a given seat.
- `python Scripts/RunSeatSmoke.py --engine <engine dir> --project <.uproject>` runs the scenario over real processes, headless: three players fill a four-seat game, a fourth is refused, the first leaves, the fourth is refused again while the empty seat is kept for the first, and the first comes back to the same seat and joins the game in progress. It reads the host's log and what each peer reports at the end.
