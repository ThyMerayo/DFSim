# Requirements and the road to a large world

What the simulation has to become, what is decided and what is still open. This page is where requirements are kept as they are agreed, and the plan that follows from them.

Most of it is not built yet. The simulation in [The factory simulation](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md) is the prototype:

- a fixed 32 x 32 grid;
- kinds, items and one machine component read from a content table (the base content has six kinds: belt, miner, furnace, chest, assembler and floor);
- structures as entities with stable ids, a saved free list and links made when building;
- every entity scanned every tick.

## Contents

- [Targets](#targets), [Units and coordinates](#units-and-coordinates)
- The simulation: [The world](#the-world), [Terrain](#terrain), [Structures](#structures), [Stacking](#stacking), [Logistics](#logistics), [Cost of a tick](#cost-of-a-tick), [Hash and snapshots](#hash-and-snapshots)
- Players: [Avatars and interaction](#avatars-and-interaction), [Sessions](#sessions)
- Around it: [The view](#the-view), [Platforms](#platforms)
- Planning: [Adding a structure](#adding-a-structure), [Open questions](#open-questions), [Later: power and fluids](#later-power-and-fluids), [Later: bulk transport](#later-bulk-transport-rail), [Order of work](#order-of-work)

## Targets

| Requirement | Value | State |
| --- | --- | --- |
| Kinds of structure | 100 or more | Agreed |
| Structures placed in the world | 1,000,000 in all, anywhere on the map | Agreed |
| World size | 4 km x 4 km, an open world on World Partition (the earlier 1,000,000 x 1,000,000 tiles was the fixed-cell prototype's figure and no longer applies) | Agreed; the exact side (4096 m proposed) is open |
| Space | A grid of 1 m cells in all three axes: every position and size is a whole number of meters (the earlier plan of continuous positions in steps of 10 cm is dropped) | Agreed |
| Structure size | Fixed by the kind, always whole meters in width, depth and height (belts too: belts stacked on each other sit 1 m apart); the smallest is 1 m x 1 m. Positions are whole meters too, so a structure fills whole cells | Agreed |
| Seats | A seat belongs to a player: whoever reconnects gets their own seat (and its inventory) back, and a newcomer never takes a seat kept for someone who left | Agreed |
| Sessions | The host advertises the session: the mods required to play, who is playing, how many seats are open, and so on | Agreed |
| Authoring | Designers define structures in the editor; engineers are needed as little as possible | Agreed |
| Saves | Saves survive patches | Agreed |
| Modding | In scope; mods add content as data only (no native code) | Agreed |
| Mod behavior | Mods can author behaviors in data (a small deterministic system shaped like the Gameplay Ability System, with no loops); the base game's performance must not depend on mods, and there is no enforced mod budget: players judge a mod's cost from a readout | Agreed; the details are proposals |
| Rotation | Quarter turns (90 degrees) only | Agreed |
| Stacking | Structures have height. Most kinds stand only on the ground or on a floor built for them; belts, vertical conveyors and tubes connect to a structure that is supported, recursively, and can be built many levels high, aligned vertically by 1 m | Agreed |
| Inclines | Inclined belts and ramps connect structures at different heights; rises and runs are whole meters, so the steepest slope is 1 m of rise per 2 m of run | Agreed |
| Build height | 1 km, one limit for the whole world (above it is out of bounds), to be set by profiling | Agreed |
| Platforms | Mid-range PCs, PS5, Xbox Series X and S, maybe Switch 2, in the same sessions | Agreed |
| Terrain | Premade in the editor: each map is static (no generation at run time, never edited); its heights are whole meters; the ground under a whole footprint must be flat; "terraforming" is a structure that fills up to a level and can be removed | Agreed; the details below are proposals |
| Alignment | Chunk borders line up with Unreal World Partition cells | Agreed |
| Camera | First or third person, not a fixed view from above: what is visible can be very many structures | Agreed; Nanite is assumed, view distances are not a concern for now |
| Avatars | Local to each client, not part of the simulation; they interact with structures and belts through commands; a disconnected avatar stays in the world with its items, and a dead avatar's inventory becomes a chest | Agreed |
| Adding a structure | Mostly data: no change to the simulation's loops | Agreed |
| Power and fluids | Wanted, but later; the design leaves room for them | Deferred |
| Determinism | As now: integers only, identical on every platform, checked by the cross-compiler run | Unchanged |

The cost of the simulation follows the 1,000,000 structures, not what is visible: every peer simulates the whole world, including what nobody looks at. The cost of the view follows what is visible, which is bounded only by view distance and detail levels.

## Units and coordinates

- One cell is 1 m, the placement grid, and a height is a level of 1 m. A 4096 m side is 4,096 cells, so x and y fit 12 bits (held in 16). The build height is one limit for the whole world, measured from the world's zero level (1 km is 1,000 levels, which fits 10 bits): above it is out of bounds and a placement there is refused.
- A structure's position is its corner cell (lowest x, y and level) and its box is whole cells from there, so an overlap test compares integer ranges and nothing is rounded.
- Areas and distances are computed in 64 bits. Division by a negative number rounds toward zero in C++, so every place that needs a floor (chunk lookup) uses one function that is tested at the borders.
- The engine works in centimeters, so a position in cells is multiplied by 100. At 4 km a float is still precise to well under a millimeter (and Unreal 5 positions are doubles), so no shifting of the origin is needed.

## The world

- **Chunks.** The map is a dense array of chunks (proposed 16 m, so 16 x 16 cells and 256 x 256 = 65,536 of them in a 4096 m world), aligned to the World Partition cells (proposed 128 m: 8 x 8 chunks each, 32 x 32 cells). Each chunk holds a list of the structures whose box touches it, kept sorted by the height of each box's bottom and then by id, so a box query narrows to a range of heights by binary search (structure height is capped, which bounds how far below to look): a tower or a dense stack does not slow down queries for the rest of the chunk. A dense array of chunks is affordable at this size, and it is simpler and more predictable than a hash table.
- **Bounded sizes.** A structure is at most one chunk wide and deep (proposed 16 m, to confirm) and has a maximum height, so a placement test touches at most four chunks. Any command that covers an area has a size cap, so no single command can stall every peer's tick. Terraforming is a structure and needs none.
- **Canonical order.** Everything that iterates does so by entity id or by position, never by the order a container happens to hold, so a peer that loaded a snapshot behaves like one that played from the start.

## Terrain

- **Baked data.** There is no generation at run time. The map is authored in the editor and baked to a terrain asset with three layers:
  - a height, in whole meters, for every point of the 1 m lattice the cells sit on (4097 x 4097 points of 16 bits, about 34 MB);
  - a ground-kind layer (what may be built on: water, cliffs and so on can forbid building);
  - a resource layer (the deposits). A deposit is authored data; what is left of it is simulation state.
- **Own copy.** The simulation keeps its own copy of all of it, because World Partition streams the Landscape per cell while every peer simulates the whole map. If the size matters on the smallest platforms it can be stored more compactly (for example 8-bit steps relative to a per-chunk base).
- **The Landscape is the source.** The bake samples the Landscape's vertices on the lattice (authored with 1 m between vertices, so the lattice is its vertices) and writes their heights to the map's terrain asset. The heights are whole meters, so the Landscape is authored on whole-meter heights, or rebuilt from the baked data; rounding a free-form one would leave a structure up to half a meter off the ground it is drawn on. The simulation interpolates on the same triangles the Landscape renders (same diagonal), so a structure neither floats nor sinks.
  - Whole-meter heights make the ground terraces and steps: a gentle slope is not something the terrain can be, so hills that are built on come from inclined structures or fill.
- **Terraforming is a structure.** A fill kind raises the ground to a flat top.
  - Its box runs from the lowest ground under its footprint up to a top set by the kind above the highest ground under it (proposed). Those two heights are worked out at placement and kept in its state, the one exception to sizes living only in the table.
  - The terrain itself is never edited: no overrides, no deltas, no terraform commands.
  - A fill follows the ordinary rules and has none of its own. Its box is tested for overlap like any other, its top is a surface that other structures stand on (so it is their support), and it can be removed whenever nothing stands on it.
  - A structure that would stand half on it and half on the ground overlaps its box and is refused. The ground under it need not be flat.
- **Flat footprints.** A structure may be placed on the ground only if every lattice point of every cell its floor covers has the same height; the structure's floor is at that level. A footprint that covers part of a cell with a step in it is refused.
- **Resources under a footprint** are counted from the resource layer's cells inside a work area (a rectangle of cells on the map, ignoring height), not looked up one structure at a time.
- **Nothing blocks a resource.** A deposit stays where the map puts it, whatever is built or filled over it, and a miner's work area counts it regardless. Something built above, scaffolding for instance, can only stop a miner by occupying the space the miner needs, which is the ordinary overlap test of placement: no rule ties resources to other structures, and the client's preview, which runs the same pure validation, shows the refusal.

## Structures

- **Definitions are a table** (see [Structure definitions](structure-definitions.md) for how they are authored, validated and referred to). Each kind is a row with a permanent numeric id (never reused, never renumbered), a name, a box size (width, depth, height), components and integer parameters. Items and recipes have tables too. A generic recipe-driven producer covers most machines (furnace, assembler, refinery); a genuinely new mechanic is a new component, anything else is a new row.
- **Attachments, in local space and rotated with the structure:** ports (position, direction, type), surfaces other structures can stand on (a rectangle at a height, with allowed tags) and work areas.
- **Content is part of the version.** The table is baked into an integer-only binary the core loads and validates (the editor's data assets are not available to the core). Its hash (of the base game and any mods in use) is exchanged at connect time next to the simulation version, so peers with different content refuse to play together instead of desyncing. The baked terrain of the map belongs to that content: its hash is exchanged too, so peers with different maps are refused as well.
- **Sizes are fixed by kind and are whole meters.** Footprint and height live in the table, never in a structure's state, so the state of a structure holds no size and every box test reads the definition. Positions are whole meters too, so a box starts on a cell and covers whole cells in width and depth and whole levels in height.
- **Inclines.** Inclined belts and ramps connect structures at different heights.
  - The steepest slope is 1 m of rise per 2 m of run (50 cm per meter, about 27 degrees, which the engine's default character settings can walk). Every kind's rise and run are checked when the definitions table is loaded, and a kind steeper than that is rejected, so no new row can break the rule.
  - An inclined piece has a fixed run and rise like any size: the steepest has a 2 m run and a 1 m rise, so sizes stay whole meters, and gentler kinds have a longer run.
  - In the simulation its box is the bounding box of the slope (conservative: nothing can be built in the triangle under it; a compound of boxes would allow that, if it matters).
  - A walkable ramp stands on the ground or a surface at its low end like other structures.
- **Entities.** A dense array with stable ids and a generation counter; a small shared header (kind, owner, rotation, position, parent (standing structures only), child count) and a state record per component in separate arrays. No pointers in state, only indices. The free list is part of the saved state. Roughly 30 to 50 MB for 1,000,000 structures.

## Stacking

- **Support.** A structure either *stands* on the ground or on one other structure's surface, or *hangs*: for the kinds that allow it (belts, tubes and the like), it is held by its connections to other structures. A standing structure has one parent (counted, see removal). A hanging one has no parent: it is supported for as long as a chain of connections leads from it to a structure that stands. Its height is derived by the simulation from what it stands on or connects to; the command carries which surface or port, never a height.
- **No structure is ever unsupported.** Every placed structure is supported at all times, and a placement or a removal that would break that is refused. It follows that any existing structure is a valid thing to connect to.
- **Placement test:** the footprint fits inside the surface, the tags match, nothing overlaps (a box test against the chunks it touches) and, on the ground, the footprint is flat. A hanging piece needs one of its ports to meet a matching port of an existing structure, and every port it meets must agree on the height.
- **Which kinds stack.** Each kind has a stacking rule, which the placement test reads from its definition. By default a structure stands only on the ground or on a surface (a floor built for the purpose): nothing stacks on other structures unless a new floor is built above. The **conduits** (belts, vertical conveyors, tubes, inclined belts) are held by connection instead: each piece must be connected, through a chain of pieces, to a structure that stands. Belts above belts are belts at levels 1 m apart, each reached through a vertical piece or an incline from the one below.
- **Vertical conduits are made of pieces.** A vertical conveyor or tube is a stack of 1 m pieces, one per meter of height, not one structure of variable height (sizes are fixed by kind). Taller fixed pieces can be added as kinds of their own. A tower is held by its chain of connections down to the piece that stands.
- **Removal.** Nothing moves once placed, and a removal that would leave any piece unsupported is never allowed.
  - A structure that others stand on cannot be removed (it keeps a child count). The interface can chain the commands, top first.
  - Any other piece of a connected group can be removed from anywhere in it, as long as every piece that was connected to it is still supported afterwards. The simulation searches from each of its neighbors for a structure that stands, stops at the first it finds, and refuses the removal if some neighbor's side has none. It does not matter where the chain was started.
  - Nothing is removed on a command's behalf: the interface can offer to take a chain down from its far end by chaining commands.
  - A belt that goes from the ground up a cliff and on over the terrain at the top can be taken down from either end or from the middle, because its top part stands. A tower with nothing at its top can only come down from the top.
- **The search is bounded.** It visits at most a fixed number of pieces, in a fixed order (proposed 10,000, far more than any belt line between standing pieces in a 4 km world), so the cost of a command is bounded and every peer reaches the same answer. If the budget runs out the removal is refused. Most pieces stand on the ground or a floor, and for those the search ends at once.
- **Caps.** There is no separate limit on floors per building or on stack depth: the build height (1 km to start) is the limit, since nothing can be built above it.

## Avatars and interaction

- **Avatars are local.** Position, movement and camera are not in the simulation, not hashed, not in snapshots and not in the lockstep queue. Other players' avatars are shown from a separate channel that is not part of the simulation (position updates through the relay, cosmetic only).
- **A disconnected avatar stays.** When a player disconnects, the host parks their avatar.
  - It issues a command for the empty seat (the host already sends that seat's empty input every tick) that records the avatar's last position and facing in the seat's state, from what the host last received over the separate channel.
  - The avatar then stands there in every peer's view and keeps its items, since the inventory belongs to the seat.
  - When the player returns to their seat, their client starts from that position and unparks it with a command.
  - This is the one case where an avatar's position is in the state. It is in snapshots, so late joiners see parked avatars without another channel, and in saves.
- **A parked avatar does not block building.** Placement tests know nothing about avatars, so someone can build over one; the client moves the avatar to the nearest free spot when the player returns.
- **A dead avatar's items become a chest.** The client decides that its avatar died and sends a died command with the position. The simulation moves the seat's whole inventory into a chest placed where the avatar died: a death-chest kind with a storage component at least as large as an avatar's inventory (checked when the content loads). If the spot is not valid (inside a structure, in the air), a bounded search in a fixed order finds the nearest valid one; if it finds none within the limit the items stay with the seat (proposed). Anyone can take the items out of the chest by interacting with it.
- **Releasing a seat ends its avatar the same way** (proposed). When the host releases a kept seat, the parked avatar is removed and its inventory becomes a chest at its position, so no inventory is left in a seat nobody will claim.
- **Interacting is a command.** Anything an avatar does to the world (open a chest, take or put items, switch something) is an interact command: the target's entity id and generation, an action and arguments. The generation makes a stale reference to a removed or replaced structure refuse deterministically.
- **Each component declares its actions,** so a new structure made of existing components gets its interactions with its table row.
- **Seats belong to players** (proposed).
  - Each client has a persistent token, a random id kept in its local save and sent when it connects, so it works across platforms without an account service.
  - The host keeps a ledger from token to seat, outside the simulation, saved with the host's save next to the snapshot.
  - A known token gets its seat back, with the seat's inventory. A new token gets a seat nobody holds a claim on, never one kept for someone who is away.
  - When every seat is taken or kept, a newcomer is refused with a clear message, and the host can release a kept seat from a menu.
  - The simulation only knows seat numbers and does not change.
  - It is not authentication: whoever has the token has the seat, which is acceptable for co-op. The ledger keys on the player's EOS Product User ID, which cannot be spoofed and does not depend on a local save; the token stays for LAN and direct connections, where there is no EOS identity.
- **The simulation holds each seat's inventory,** because taking from a chest changes simulation state. It is in the hash and in snapshots.
- **Belts.** Items sit on a segment at a distance along it. Taking or putting names the segment and a distance, projected forward by the input delay (the command runs that many ticks after the click, and the belt moves meanwhile); the nearest item within a tolerance is taken, otherwise the command is refused. Putting needs a gap.
- **Reach is not checked** by the simulation, which does not know where avatars are; the client checks it loosely. Acceptable for co-op.
- **Standing on a moving belt** carries the avatar: a local effect from the belt's definition (direction and speed), with no state; a vertical conveyor carries it up or down the same way.

## Logistics

- **Links are made when building, not each tick.** Placing or removing a structure looks for ports near its own and stores explicit links (entity id and port index). The tick follows stored links and does no spatial queries. Ports face one of six directions, the four horizontal ones and up or down, so a belt can feed the bottom of a vertical conveyor or leave its top, and the search covers all six neighbors.
- **Belts are segments** with item positions along their length in fixed point, not an item per tile. An inclined piece has a path length that is a whole number in the table (the slope's length, rounded once), so no square root is taken at run time.

## Cost of a tick

- **Only what has work is updated.** Idle or blocked structures sleep and their neighbors wake them. A machine stores the tick it is ready at instead of counting progress. The schedule is ordered by (tick, id).
- **Updates are staggered** by id so that belts do not all move on the same tick.
- **Network-wide systems** (power, fluids), if any, are incremental, never a scan.

## Hash and snapshots

- **Incremental hash.** The state hash is a sum of a mixed per-entity hash, so a change costs the change only and the order of the entities does not matter. A hash per chunk lies below it: a desync report can name the chunks that differ.
- **Chunked snapshots.** Chunks carry revision counters, so a capture shares the unchanged ones. They are compressed and streamed to a late joiner, and the chunks under their camera can go first. The 64 MiB state limit and the 16 KiB pieces are revisited.
- **Validation on load.** A loaded snapshot is checked (no overlaps, every support valid, every hanging structure reaches one that stands, the index agrees with the entities, child counts right), so a corrupt or hostile one cannot break the world.

## The view

- **The visible count is not bounded.** The camera is first or third person, so from a hill it can see structures out to the view distance, in the worst case a large part of the 1,000,000. The budget is set by distance and detail levels, not by a window. None of this touches the simulation or the hash.
- **Streamed by chunk around the camera and the avatar,** in step with World Partition. The view keeps instance data per chunk and rebuilds a chunk only when its revision changes; chunks come and go with the stream radius. The data is copied as compact records at a tick boundary, so the heavy work can run off the game thread.
- **Nanite carries the geometry.** Nanite is assumed, so the structures' meshes are Nanite static meshes in instanced components and the engine does the detail levels and the culling; view distances are not a concern for now. Moving and translucent parts (items on belts, machine effects) stay outside Nanite and run only near the camera, drawn from the simulation's state with interpolation. Merged per-chunk proxies are an optimization to add only if a test scene of 1,000,000 structures shows it is needed. Whether Nanite runs on Switch 2 has to be checked if that platform stays in scope; if not, it needs a fallback path (distance culling, simpler meshes, merged proxies).
- **Instancing:** one instanced component per kind and chunk, so a chunk whose revision changed rebuilds only its own instances.
- **The terrain is a premade, static World Partition Landscape** (Nanite), authored in the editor; the simulation reads the heightmap baked from it (see Terrain). Filled ground is a structure with its own mesh.
- **Collision and picking belong to the engine.** Avatars collide with the collision shape of each kind's art (a box for most, a slope for ramps and inclined belts), local to each client; the simulation uses only the box. To place a structure the view traces from the camera, takes the surface it hits (a support id, or the ground), snaps the point to its cell and sends the command; the simulation validates it again at the execution tick. The same pure validation function draws the preview ghost.

## Adding a structure

1. Add a row to the definitions table (box, ports, surfaces, behavior, parameters), with a new id.
2. Add the art, keyed by the id.
3. If it needs a behavior that does not exist, implement that behavior once; later structures reuse it.

Tests are generated from the table: every definition is placed, removed, saved, restored and hashed, and the random games of the cross-compiler check draw from all of them, so a new row is covered without new test code.

## Platforms

Mid-range PCs, PS5, Xbox Series X and S, and maybe Switch 2 play in the same sessions.

- **The slowest peer sets the pace.** In lockstep every peer runs every tick, so the cost of a tick with 1,000,000 structures in the world has to fit the weakest platform in a session. The Series S and Switch 2 have the least memory and the slowest processors of the list (to be confirmed against each platform's current documentation). The tick rate and the per-tick budget are set from measurements on them, not on a development PC; a PC with a throttled processor is the stand-in until a dev kit is at hand.
- **Rendering is separate.** The frame rate does not depend on the tick rate: the view interpolates between ticks, so a lower tick rate (to be chosen, perhaps well below 30 a second) costs the responsiveness of building, not the smoothness of the picture.
- **Memory.** 1,000,000 structures are tens of megabytes of state. Capturing a snapshot for a late joiner must not double it, which is what sharing unchanged chunks by revision avoids.
- **Another processor architecture.** Switch 2 is ARM-based, so if it is a target the cross-compiler check has to include an ARM64 build: the guarantee that every platform computes the same state is only as good as the platforms it was compared on.
- **A console can host.** Listen-server hosting puts the relay and the tick on the host's machine; a dedicated server is the alternative for sessions that include the weakest platforms.

## Sessions

The host advertises the session, so that a player can decide before connecting:

- **The game:** its name, the map and the version (the simulation version and the hash of the content set).
- **The mods required to play,** each with its pack id, name, version, hash and, when there is one, where to get it (for example a workshop id), so a client can see what it lacks or has in the wrong version before it tries to join.
- **Who is playing and the seats:** display names, and which seats are open, taken or kept for a player who is away. A returning player is shown their own kept seat, so the session is joinable for them even when it looks full.
- **How far the game has got** (the tick or play time), the platforms in the session, and whether it is open, for friends only or protected by a password.

It is published through the platforms' session services:

- **As attributes.** EOS Sessions take attributes for a session, and Steam lobbies take matchmaking metadata, so the information above is defined once, in our code, as a flat set of key-value pairs with fixed keys and integer or short-string values, and mapped onto EOS Sessions attributes; the same set could be written to Steam lobby metadata if that were ever wanted.
- **Searchable and detail.** One group is what players filter on (game version, content-set hash, map, seats open, privacy, platform mix, the number of required mods); the other is shown once a session is selected (the full list of required mods, the players, the kept seats, progress). The limits on counts and lengths differ per service and have to be checked. The lists are compact (ids and hashes, with names resolved from them), and if a service has no room for them they are sent when the client joins the lobby, before it connects to the game.
- **Updated on events, not constantly.** When a player joins or leaves, a seat is kept or released, or the map changes; progress only every minute or so, since services limit how often attributes may be updated.
- **Cross-play through EOS (EOS Plus, agreed).** Sessions live on EOS, which works across platforms, with the Steam and console services kept next to it for what they provide (friends, presence, invites, achievements). A player's identity in the ledger is their EOS Product User ID. Steam lobbies are then not needed for the sessions themselves. Each console also has its own rules for sessions and invites, which still have to be checked.
- **Kept seats.** The host also publishes a salted hash of the identity of each kept seat in the details, so a returning player's client can see its own and show the session as joinable.

A player who lacks a mod of a game gets its data from the host (see [Fetching a mod](content-assets.md#fetching-a-mod)); how they get its art is an open question under Mods in [Structure definitions](structure-definitions.md).

## Open questions

- The world's exact side and the chunk (16 m) and World Partition cell (128 m) sizes.
- How terraced ground looks and plays: whether the view smooths the Landscape between the whole-meter heights (the simulation would still use the terraces), and how players get gentle hills, from ramps and fill.
- The size of the removal search budget (10,000 pieces proposed).
- Whether the space under a slope must be buildable (the page assumes not: the box is the bounding box of the slope; a compound of boxes would allow it).
- The tick rate and the CPU and memory budgets per tick. Decided: the tick rate may be as low as 4 a second, but all 1,000,000 structures must be handled. A first measurement on a PC stands in for the targets and fits the full world in 22 to 55 ms of a 250 ms tick ([Budgets](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/budgets.md)); to be confirmed on a console dev kit.
- How many of the 1,000,000 structures work at once, and whether belts need a compressed lane model.
- How the fill structures work out their top (proposed: a fixed height above the highest ground under them) and how many kinds there are.
- How many players, and the cost of a late join with a full-size world.
- What can kill an avatar, whether a parked avatar can be killed, and where a player respawns.
- The attribute limits of EOS Sessions, and each console's rules for sessions and invites.
- The size of the Landscape has to be one the editor supports (it follows from the component layout; for example 4095 quads, so 4096 vertices at 1 m), so the world side may have to become 4095 m or similar instead of 4096 m. To be checked in the editor.

## Later: power and fluids

Wanted, but not in the first steps. Ports already have a type, so power and fluid connections are links like the belt ones, made when building. What has to be decided when they come is how a network is kept: it must be updated incrementally (a connection joins or splits networks), never rebuilt by a scan, and its state goes into the hash and the snapshot like everything else.

## Later: bulk transport (rail)

Wanted, after the first steps: a rail system that moves large amounts of items and players between distant parts of the 4 km world, where belts are too slow and too many. Nothing is decided; these are the constraints that follow from the rest of the design and the questions to settle:

- **A network, like power and fluids.** Track pieces are structures with ports of a rail type; building one links it to its neighbors, and the track graph (junctions, stations, signals) is updated incrementally when a piece is placed or removed, never rebuilt by a scan, and its state goes into the hash and the snapshot.
- **Trains are simulation entities, not decoration.** Where a train is and what it carries decide what a station receives, so they are in the hash and the snapshot. A train moves along its track by an integer distance in whole units a tick (a piece's length is a whole number in the table, as a belt's is), so no square root or float is taken in the simulation; the view interpolates the picture between ticks.
- **Cost follows the trains, not the track.** A long track with no train on it costs nothing a tick: only moving trains and stations that are loading or unloading are in the active set. Track crosses chunks, so a piece belongs to the chunks its box touches like any structure.
- **Stations are where items and trains meet:** loading and unloading go through ports like a belt's, and a schedule (a list of stations, with what to wait for) is data on the train, so a mod can add trains and wagons without code.
- **To decide:** whether trains can collide and block each other (signals and blocks) or pass through; whether players ride them (an avatar is local and not in the simulation, so riding is a view matter); the size of a wagon's cargo against a stack; how a train that loses its track is handled (a piece taken down under it); and the cap on trains in a world.

## Order of work

Each step is its own change and keeps the existing tests and the cross-compiler check green.

1. Budgets: tick rate, memory and CPU per tick for the slowest target, from a throwaway synthetic test (a throttled PC stands in until a console dev kit is at hand). First pass done: see [Budgets](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/budgets.md).
2. The definitions table and component dispatch on the current world, replacing the building enum. First version done, with a table of items and one machine component for every structure (stacks, work, items handed on): see [Structure definitions](structure-definitions.md#what-is-built).
3. Units, the chunked world, entities (a first version is in: dense slots with generations, the saved free list and links made when building, on the 32 x 32 grid) and the spatial index, with box placement, rotation, the support rule (including attachment by connection and inclines) and the baked terrain data (with the editor step that bakes it from the Landscape).
4. The active set, scheduling and staggering, replacing the scans.
5. Avatar interaction: per-seat inventories and interact commands on structures and belts.
6. The incremental and per-chunk hash, then chunked and streamed snapshots.
7. The effects component and mod packs: attributes, tags and effects, the content set and its validation, the per-mod cost readout (after the hash and snapshots, because its state must be in them).
8. The streamed view: chunks around the camera, Nanite instancing, the streamed Landscape and picking by trace.
9. Terraforming structures (fill kinds with a top surface).
10. Power and fluid networks, once the steps above stand.
11. Scale tests: a synthetic world of 1,000,000 structures with time and memory budgets, a view test scene of the same size, and a smaller world in the cross-compiler comparison, including an ARM64 build, and a synthetic world of mod structures, to see what mod cost looks like on each platform.
