# Requirements and the road to a large world

What the simulation has to become, what is decided and what is still open. Nothing here is built yet: the simulation in [The factory simulation](factory-simulation.md) is the prototype (a fixed 32 x 32 grid, five building kinds, every tile scanned every tick). This page is where requirements are kept as they are agreed, and the plan that follows from them.

## Targets

| Requirement | Value | State |
| --- | --- | --- |
| Kinds of structure | 100 or more | Agreed |
| Structures placed in the world | 1,000,000 in all, anywhere on the map | Agreed |
| World size | 4 km x 4 km, an open world on World Partition (the earlier 1,000,000 x 1,000,000 tiles was the fixed-cell prototype's figure and no longer applies) | Agreed; the exact side (4096 m proposed) is open |
| Space | Continuous, not cells: positions in steps of 10 cm | Agreed |
| Structure size | Fixed by the kind, always whole meters in width, depth and height (belts too: belts stacked on each other sit 1 m apart); the smallest is 1 m x 1 m. Positions stay in 10 cm steps | Agreed |
| Seats | A seat belongs to a player: whoever reconnects gets their own seat (and its inventory) back, and a newcomer never takes a seat kept for someone who left | Proposed |
| Rotation | Quarter turns (90 degrees) only | Agreed |
| Stacking | Structures have height. Most kinds stand only on the ground or on a floor built for them; belts, vertical conveyors and tubes can be built many levels high, aligned vertically by 1 m | Agreed; the build height and what supports them are open |
| Terrain | Fixed for the whole game, never edited; the ground under a whole footprint must be flat; "terraforming" is a structure that fills up to a level and can be removed | Agreed; the details below are proposals |
| Alignment | Chunk borders line up with Unreal World Partition cells | Agreed |
| Camera | First or third person, not a fixed view from above: what is visible can be very many structures | Agreed; Nanite is assumed, view distances are not a concern for now |
| Avatars | Local to each client, not part of the simulation; they interact with structures and belts through commands | Agreed |
| Adding a structure | Mostly data: no change to the simulation's loops | Agreed |
| Power and fluids | Wanted, but later; the design leaves room for them | Deferred |
| Determinism | As now: integers only, identical on every platform, checked by the cross-compiler run | Unchanged |

The cost of the simulation follows the 1,000,000 structures, not what is visible: every peer simulates the whole world, including what nobody looks at. The cost of the view follows what is visible, which is bounded only by view distance and detail levels.

## Units and coordinates

- One step is 10 cm, the placement grid. A 4096 m side is 40,960 steps, so x and y fit 16 bits. Heights are in steps too.
- Areas and distances are computed in 64 bits. Division by a negative number rounds toward zero in C++, so every place that needs a floor (chunk lookup) uses one function that is tested at the borders.
- The engine works in centimeters, so a position in steps is multiplied by 10. At 4 km a float is still precise to well under a millimeter (and Unreal 5 positions are doubles), so no shifting of the origin is needed.

## The world

- **Chunks.** The map is a dense array of chunks (proposed 16 m, so 256 x 256 = 65,536 of them in a 4096 m world), aligned to the World Partition cells (proposed 128 m: 8 x 8 chunks each, 32 x 32 cells). Each chunk holds a list of the structures whose box touches it, kept sorted by the height of each box's bottom and then by id, so a box query narrows to a range of heights by binary search (structure height is capped, which bounds how far below to look): a tower or a dense stack does not slow down queries for the rest of the chunk. A dense array of chunks is affordable at this size, and it is simpler and more predictable than a hash table.
- **Bounded sizes.** A structure is at most one chunk wide and deep (proposed 16 m, to confirm) and has a maximum height, so a placement test touches at most four chunks. Any command that covers an area has a size cap, so no single command can stall every peer's tick. Terraforming is a structure and needs none.
- **Canonical order.** Everything that iterates does so by entity id or by position, never by the order a container happens to hold, so a peer that loaded a snapshot behaves like one that played from the start.

## Terrain

- **A pure function.** Height, ground kind and resource are an integer function of (seed, position), sampled on a lattice (proposed 1 m) and interpolated on triangles with fixed point. Nothing of the terrain is stored, and it is never changed.
- **One source for the sim and the view.** The terrain mesh samples the same integer function (and the same triangulation) and only then converts to floats, so a structure never floats above the ground or sinks into it.
- **Terraforming is a structure.** A fill kind raises the ground to a flat top: its box runs from the lowest ground under its footprint up to a top set by the kind above the highest ground under it (proposed). Those two heights are worked out at placement and kept in its state, the one exception to sizes living only in the table. The terrain itself is never edited: no overrides, no deltas, no terraform commands. A fill follows the ordinary rules and has none of its own: its box is tested for overlap like any other, its top is a surface that other structures stand on (so it is their support), and it can be removed whenever nothing stands on it. A structure that would stand half on it and half on the ground overlaps its box and is refused. The ground under it need not be flat.
- **Flat footprints.** A structure may be placed on the ground only if every lattice point of every lattice cell its floor touches has the same height; the structure's floor is at that height. This is conservative: a footprint that only partly covers a sloped cell is refused.
- **Resources under a footprint** are counted from integer sample points inside a work area (a rectangle on the map, ignoring height), not looked up per tile.
- **Nothing blocks a resource.** A deposit stays where the terrain function puts it, whatever is built or filled over it, and a miner's work area counts it regardless. Something built above, scaffolding for instance, can only stop a miner by occupying the space the miner needs, which is the ordinary overlap test of placement: no rule ties resources to other structures, and the client's preview, which runs the same pure validation, shows the refusal.

## Structures

- **Definitions are a table.** Each kind is a row with a permanent numeric id (never reused, never renumbered), a name, a box size (width, depth, height), a behavior and integer parameters. Items and recipes have tables too. A generic recipe-driven producer covers most machines (furnace, assembler, refinery); a genuinely new mechanic is a new behavior, anything else is a new row.
- **Attachments, in local space and rotated with the structure:** ports (position, direction, type), surfaces other structures can stand on (a rectangle at a height, with allowed tags) and work areas.
- **Content is part of the version.** The table is baked into an integer-only binary the core loads and validates (the editor's data assets are not available to the core). Its hash is exchanged at connect time next to the simulation version, so peers with different content refuse to play together instead of desyncing.
- **Sizes are fixed by kind and are whole meters.** Footprint and height live in the table, never in a structure's state, so the state of a structure holds no size and every box test reads the definition. Positions are in 10 cm steps, so a box can start on any step, but its width, depth and height are always a whole number of meters.
- **Entities.** A dense array with stable ids and a generation counter; a small shared header (kind, owner, rotation, position, support, child count) and a state record per behavior in separate arrays. No pointers in state, only indices. The free list is part of the saved state. Roughly 30 to 50 MB for 1,000,000 structures.

## Stacking

- **Support.** A structure stands on the ground or on one other structure's surface. Its height is derived by the simulation from that support; the command never carries one.
- **Placement test:** the footprint fits inside the surface, the tags match, nothing overlaps (a box test against the chunks it touches) and, on the ground, the footprint is flat.
- **Removal.** A structure that still carries others cannot be removed (it keeps a child count). The interface can chain the commands, top first. Nothing moves once placed.
- **Which kinds stack.** Each kind has a stacking rule, which the placement test reads from its definition. By default a structure stands only on the ground or on a surface (a floor built for the purpose): nothing stacks on other structures unless a new floor is built above. The **conduits** (belts, vertical conveyors, tubes) are free-standing instead (proposed): they need no support, only a free box above the ground, at any level up to the build height. Belts above belts are simply belts at levels 1 m apart.
- **Vertical conduits are made of pieces.** A vertical conveyor or tube is a stack of 1 m pieces, one per meter of height, not one structure of variable height (sizes are fixed by kind). Taller fixed pieces can be added as kinds of their own. Since conduits need no support, any piece can be removed at any time and there are no child counts to keep for them.
- **The command carries a level for free-standing kinds,** the exception to a height that is always derived. The client snaps it to whole meters relative to what the camera aims at (the ground or a neighboring conduit); the simulation only checks that the box is free, above the ground over its whole footprint and below the build height.
- **Caps.** Floors per building and the number of children per structure are limited, and so is the build height.

## Avatars and interaction

- **Avatars are local.** Position, movement and camera are not in the simulation, not hashed, not in snapshots and not in the lockstep queue. Other players' avatars are shown from a separate channel that is not part of the simulation (position updates through the relay, cosmetic only).
- **Interacting is a command.** Anything an avatar does to the world (open a chest, take or put items, set a recipe, switch something) is an interact command: the target's entity id and generation, an action and arguments. The generation makes a stale reference to a removed or replaced structure refuse deterministically.
- **Each behavior declares its actions,** so a new structure of an existing behavior gets its interactions with its table row.
- **Seats belong to players** (proposed). Each client has a persistent token, a random id kept in its local save and sent when it connects, so it works across platforms without an account service. The host keeps a ledger from token to seat, outside the simulation, saved with the host's save next to the snapshot. A known token gets its seat back, with the seat's inventory; a new token gets a seat nobody holds a claim on, never one kept for someone who is away. The simulation only knows seat numbers and does not change. It is not authentication: whoever has the token has the seat, which is acceptable for co-op.
- **The simulation holds each seat's inventory,** because taking from a chest changes simulation state. It is in the hash and in snapshots.
- **Belts.** Items sit on a segment at a distance along it. Taking or putting names the segment and a distance, projected forward by the input delay (the command runs that many ticks after the click, and the belt moves meanwhile); the nearest item within a tolerance is taken, otherwise the command is refused. Putting needs a gap.
- **Reach is not checked** by the simulation, which does not know where avatars are; the client checks it loosely. Acceptable for co-op.
- **Standing on a moving belt** carries the avatar: a local effect from the belt's definition (direction and speed), with no state; a vertical conveyor carries it up or down the same way.

## Logistics

- **Links are made when building, not each tick.** Placing or removing a structure looks for ports near its own and stores explicit links (entity id and port index). The tick follows stored links and does no spatial queries. Ports face one of six directions, the four horizontal ones and up or down, so a belt can feed the bottom of a vertical conveyor or leave its top, and the search covers all six neighbors.
- **Belts are segments** with item positions along their length in fixed point, not an item per tile.

## Cost of a tick

- **Only what has work is updated.** Idle or blocked structures sleep and their neighbors wake them. A machine stores the tick it is ready at instead of counting progress. The schedule is ordered by (tick, id).
- **Updates are staggered** by id so that belts do not all move on the same tick.
- **Network-wide systems** (power, fluids), if any, are incremental, never a scan.

## Hash and snapshots

- **Incremental hash.** The state hash is a sum of a mixed per-entity hash, so a change costs the change only and the order of the entities does not matter. A hash per chunk lies below it: a desync report can name the chunks that differ.
- **Chunked snapshots.** Chunks carry revision counters, so a capture shares the unchanged ones. They are compressed and streamed to a late joiner, and the chunks under their camera can go first. The 64 MiB state limit and the 16 KiB pieces are revisited.
- **Validation on load.** A loaded snapshot is checked (no overlaps, every support valid, the index agrees with the entities, child counts right), so a corrupt or hostile one cannot break the world.

## The view

- **The visible count is not bounded.** The camera is first or third person, so from a hill it can see structures out to the view distance, in the worst case a large part of the 1,000,000. The budget is set by distance and detail levels, not by a window. None of this touches the simulation or the hash.
- **Streamed by chunk around the camera and the avatar,** in step with World Partition. The view keeps instance data per chunk and rebuilds a chunk only when its revision changes; chunks come and go with the stream radius. The data is copied as compact records at a tick boundary, so the heavy work can run off the game thread.
- **Nanite carries the geometry.** Nanite is assumed on every platform, so the structures' meshes are Nanite static meshes in instanced components and the engine does the detail levels and the culling; view distances are not a concern for now. Moving and translucent parts (items on belts, machine effects) stay outside Nanite and run only near the camera, drawn from the simulation's state with interpolation. Merged per-chunk proxies are an optimization to add only if a test scene of 1,000,000 structures shows it is needed.
- **Instancing:** one instanced component per kind and chunk, so a chunk whose revision changed rebuilds only its own instances.
- **The terrain never changes at run time,** so it can be a normal World Partition Landscape (Nanite) built from the same height data the simulation reads, or meshes generated per chunk from the function; either way it must match the simulation exactly. Filled ground is a structure with its own mesh.
- **Collision and picking belong to the engine.** Avatars walk on and collide with simple boxes made from the definitions (footprint and height), local to each client. To place a structure the view traces from the camera, takes the surface it hits (a support id, or the ground), snaps the point to 10 cm and sends the command; the simulation validates it again at the execution tick. The same pure validation function draws the preview ghost.

## Adding a structure

1. Add a row to the definitions table (box, ports, surfaces, behavior, parameters), with a new id.
2. Add the art, keyed by the id.
3. If it needs a behavior that does not exist, implement that behavior once; later structures reuse it.

Tests are generated from the table: every definition is placed, removed, saved, restored and hashed, and the random games of the cross-compiler check draw from all of them, so a new row is covered without new test code.

## Open questions

- The world's exact side, the terrain lattice (1 m proposed) and the chunk (16 m) and World Partition cell (128 m) sizes.
- The build height (how high anything can be built), and how many floors a building may have.
- Whether conduits really need no support (proposed), or must connect to something supported, which would make the order of removal matter.
- Inclined belts and ramps are not covered: the pieces here are level or vertical.
- The slowest hardware to support, which sets the tick budget.
- How many of the 1,000,000 structures work at once, and whether belts need a compressed lane model.
- How the fill structures work out their top (proposed: a fixed height above the highest ground under them) and how many kinds there are.
- How many players, and the cost of a late join with a full-size world.
- What the host does when every seat is either taken or kept for a player who left (refuse the newcomer, or let the host release a seat), and what becomes of the inventory of a released seat.
- Where the terrain comes from: the integer function (procedural, from a seed) or a heightmap authored in the editor and shipped as content that the simulation reads (about 32 MB at 1 m over 4096 m, in the content hash). It also decides how the engine Landscape is made.

## Later: power and fluids

Wanted, but not in the first steps. Ports already have a type, so power and fluid connections are links like the belt ones, made when building. What has to be decided when they come is how a network is kept: it must be updated incrementally (a connection joins or splits networks), never rebuilt by a scan, and its state goes into the hash and the snapshot like everything else.

## Order of work

Each step is its own change and keeps the existing tests and the cross-compiler check green.

1. The definitions table and behavior dispatch on the current world, replacing the building enum.
2. Units, the chunked world, entities and the spatial index, with box placement, rotation, the support rule and the terrain function.
3. The active set, scheduling and staggering, replacing the scans.
4. Avatar interaction: per-seat inventories and interact commands on structures and belts.
5. The incremental and per-chunk hash, then chunked and streamed snapshots.
6. The streamed view: chunks around the camera, Nanite instancing, generated terrain meshes and picking by trace.
7. Terraforming structures (fill kinds with a top surface).
8. Power and fluid networks, once the steps above stand.
9. Scale tests: a synthetic world of 1,000,000 structures with time and memory budgets, a view test scene of the same size, and a smaller world in the cross-compiler comparison.
