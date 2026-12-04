# Structure definitions and references

How a kind of structure is defined and how it is referred to, from authoring in the editor to a command on the wire. The table, the machine component and the validation are built for the current factory (see What is built); everything else here is design. The requirements it serves are in [Requirements and scale](requirements.md), and what is proposed rather than decided is marked as such.

The short version: a kind is a row in an immutable table, and every reference to it is a small integer. A reference to a kind and a reference to a placed structure are different things and are stored differently.

## What is decided

- Designers define structures in the editor, and engineers are needed as little as possible.
- Saves survive patches.
- Modding is in scope, including behaviors authored by mods, as long as the base game's performance does not depend on mods.

These shape the rest of the page; what is only a proposal is marked as such.

## What is built

The first version of the table is `FContent` in `Factory/FactoryContent.h`, which the factory simulation is given and which replaced its building enum (see [The factory simulation](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#content)).

**Built:**

- A table of items: a permanent id (the pack id and a number in the pack) and a stack size, with a runtime index that is the position from 1, held in 16 bits in the state.
- A table of kinds: rows with a permanent id and a runtime index likewise.
- Pack ids: the table is sorted by (pack, number), the content hash and the saves include the pack, and several packs compile into one table (see [Authoring content in Unreal](content-assets.md#several-packs)).
- A table of recipes: a time, and up to four items with an amount that go in and up to four that come out.
- One component, the machine, in a table of its own: stacks that take items in, a recipe that turns them into others, and items handed on. A belt, a miner, a furnace, an assembler and a chest are the same component with different numbers.
- A placement rule (needs ore) that is a flag of the kind.
- `Validate`, and a hash that goes into the hash and the saves of the simulation.
- Saves that name kinds and items by id.

The base content has the belt, miner, furnace, chest and assembler, and the tests also run a made-up one.

**Not built:**

- the other components of the menu below;
- one stack size per item in the base content;
- the bake to a binary table (one editor asset per item, recipe and structure, a pack, the pack ids and compiling several packs are built: see [Authoring content in Unreal](content-assets.md));
- sockets (boxes and item ports are in the table, the Data Assets, the compiler and the mod bundle: see [The factory simulation](https://github.com/ThyMerayo/DFSimLib/blob/main/docs/factory-simulation.md#boxes-and-ports));
- tombstones and migrations;
- the art table and the effects component.

## Defining a kind

- **Authoring.** A designer makes one editor asset per structure. It holds the simulation fields and the art (mesh, material, icon, sounds). A bake step extracts only the simulation fields into an integer-only binary table; the art goes into a separate runtime asset keyed by kind id. The core never sees a `UObject` or a string: names exist for people and tools only.
- **Permanent id.** Every kind has an id that is never reused or renumbered: a pack id (0 for the base game; a mod has a random 64-bit one made when the mod is created) and a local 16-bit number. A registry file in the pack's source control maps name to local id, and the bake fails on a duplicate or on the reuse of a deleted id.
- **Lookup.** At load the content set (the base game and the mods of the session) is flattened into one table, and the runtime index of a kind is its position when sorted by (pack, local id), so every peer with the same set gets the same indices. The table is a plain array indexed by that number; there is no map. A retired kind stays as a tombstone row: it cannot be placed, but old saves that contain it still load.
- **What a row holds.** The row is small and uniform:
  - the box (width, depth and height in whole meters) and the stacking rule;
  - its components, each with an index into that component's parameter table;
  - ports: a position on the box, one of six directions and a type;
  - sockets: the surfaces others can stand on, with tags;
  - the work area, the build cost and the actions an avatar can take on it.
- **Components.** A kind is a few components from a fixed menu (the machine, which covers belts, miners, furnaces, assemblers and chests, and then fill, floor, power node and so on) rather than one behavior. Each has its own parameter table, so there is no one struct with a field for everything, and a new component adds a table and leaves the others alone. A designer composes a new structure from the menu without an engineer; an engineer is needed for a new component (a genuinely new mechanic that effects cannot express, see below) or a new action. Components update in a fixed order, their interactions are documented, and how many a kind may combine is limited (proposed).
- **Designer tooling.** The asset editor does the work an engineer would otherwise do: it lists the components and their parameters, shows the box, ports and sockets in the viewport with handles, allocates the id from the registry, runs the validation when the asset is saved and shows each message next to the field at fault, and can duplicate an existing kind.
- **Related tables.** Items, recipes and tags are tables with permanent ids too. The machine of a kind points to the recipe it works: a kind has one, since its look and its number of inputs and outputs go with it, and nothing in the game changes it.

## Validation

Everything is checked when the table is baked and again when it is loaded, because a file from a client is not trusted:

- ids are unique and every id a row refers to exists;
- sizes are whole meters and the slope of an incline is at most 1:2;
- ports lie on the faces of the box and sockets inside it;
- parameter ranges cannot overflow the integers they are used in;
- the height of a kind is within the build height.

Content from mods gets the strictest version of this: caps on counts and nesting and on the number of ports and sockets. The loader is tested with malformed and hostile files.

## The content object

The loaded table (the whole content set) is immutable and is passed to the simulation rather than held in a global, so tests can use several content sets. No pointer into it is ever stored in state. Its hash is exchanged at connect time and recorded in replays and snapshots, and a snapshot refuses to load into different content (see [Requirements and scale](requirements.md)).

## Referring to a kind

| Where | What is stored |
| --- | --- |
| State (the header of a structure) | The runtime kind index, 16 bits |
| A place command | The runtime kind index |
| A save or a replay file | The pack id and local id, through a directory of the packs the file uses; mapped to runtime indices when it is loaded. A save names the pack by its position among the packs of the content (one byte), which the content hash fixes, and also lists the pack ids of its mods (see [Saves and replays](content-assets.md#saves-and-replays)), so the content is found before it is loaded |
| The view | The art table, keyed by kind (pack and local id); a tool checks that every kind has art |
| Code | Rarely by name: behaviors find what they need through the data (roles, tags). Tests and bots use constants generated from the registry |

## Referring to a placed structure

| Where | What is stored |
| --- | --- |
| Commands (remove, interact, place on a support) | Entity id plus generation |
| Links, parents and child counts inside the state | The plain entity index |

- **Why two forms.** A command is made from what the player saw and runs later, so its target may be gone or its slot reused: the generation makes that fail the same way on every peer. Inside the simulation the rule that no structure is ever unsupported means a reference never dangles, so the index alone is enough.
- **Never by position.** Remove and interact name an id. A position is ambiguous once things stack, and the client's trace already has the id.
- **Width (proposed).** A `u32` with 24 bits of index and 8 of generation. A stale reference lives for a few ticks, so the generation wrapping is not a practical risk.

## Authored behaviors: effects

Behaviors that designers and modders author in data, not in code. The shape is borrowed from Unreal's Gameplay Ability System (attributes, tags, effects, abilities, cues), but it is a small deterministic system of our own, not the engine's: that one is floating point, built on `UObject`s, replicated and predicted, none of which suits a lockstep simulation (which needs no prediction at all).

- **A component like the others.** The effects component is one more entry in the component menu. A kind that uses it declares attributes, tags and effects in its parameter table; everything else about the kind is unchanged.
- **Attributes** are named integer (fixed-point) values on a structure, declared by its kind with a default, a minimum and a maximum (heat, charge, durability). They are part of its state, hashed and saved. Adding one to a shipped kind is allowed only at the end with a default, as for any state layout.
- **Tags** are permanent ids from a tag table, kept as a small bitset on the structure. Effects require, grant or remove them.
- **Effects** are rows: a trigger (every N ticks, an item arriving at a port, an avatar action, being placed or removed, an attribute crossing a threshold), conditions (tags, attribute comparisons) and modifiers (set, add or scale an attribute; grant or remove a tag; consume, produce or pass on items; start another effect). An effect can last for a time and has a stacking rule with a cap.
- **Abilities** are the actions an avatar can take on the structure: an action is an effect with a cost and a cooldown.
- **Cues** (a sound, particles, a light) are presentation only. The view maps tags and attribute changes to cues by kind; they are not in the simulation or the hash.
- **Expressions are not a program (no loops, agreed).** Conditions and magnitudes are small expressions over fixed-point integers: constants, attributes, arithmetic, comparison, min, max and clamp. No loops and no calls, so every effect ends and its worst-case cost is known when the content loads. Overflow saturates, and division by zero has a defined result.
- **Reach.** An effect can touch its own structure, the structures linked to its ports and the items on them, and, within limits, an area around it (proposed: a radius and a count, both capped, for auras). It cannot search the world, create structures or define a new kind of network: power and fluids are features of the engine that effects can use.
- **Order.** Effects run in (tick, entity id, effect index) order, and modifiers apply in a fixed order (set, then add, then scale).
- **No bytecode tier is planned.** If a real need for loops ever appears, the next step would be a deterministic bytecode interpreter with a fuel limit (no JIT: consoles forbid it); nothing here prevents it, but it is not part of the plan.

## Mods and performance

The base game must not pay for mod support.

- **No mods, no cost.** The effects component is built in, but nothing of it runs unless a kind uses it: no interpreter state, and no branch added to the hot paths of belts or producers, which stay native. A CI gate runs the scale test with the mod system built in and none loaded, and the numbers must not change.
- **Cost follows activity.** Effects are scheduled like everything else (timers and events on the active set), so a structure whose effects are not triggered costs nothing.
- **Hot kinds stay native.** The effects component is for behavior that happens now and then (a lamp, a heater, a trigger). Kinds that exist in the hundreds of thousands, belts first, use native components. The base game uses effects for its own low-frequency kinds, which also keeps the system honest.
- **No enforced budget.** Players decide whether a mod's performance is reasonable, so there is no per-tick limit on mods. The design gives them information instead: the cost of each effect is estimated when the content loads and measured while playing, and a readout per mod (time per tick, how many of its structures are active) is shown to the host in the lobby and on the pause screen and written to the log, so the host can see what a mod costs before and during a session and take it out. The consequence is the lockstep one: a heavy mod slows the tick for everyone, since the slowest peer sets the pace. That is the players' choice, and it never reaches a session without mods.
- **Bounded state.** The number of attributes, tags and active effects per structure, and the size of an area effect, are capped, since this state is hashed, saved and sent to late joiners.
- **Measured.** The scale tests include a synthetic world of mod structures, to see what mod cost looks like on each platform; the numbers calibrate the readout and are not a limit.

## Changing content over time

Saves must survive patches, so what a patch may change is part of the design.

- **Three kinds of field.** *Free* fields can change at any time: speeds, costs, recipes, art, names (state holds no stats). *Frozen* fields cannot change for an id once it has shipped: the box, ports, sockets, stacking rule and the components of a kind, because structures in existing saves depend on them. *Versioned* fields change only together with a migration. The bake compares the content with the manifest of the last release and refuses a change to a frozen field. To change one, the designer adds a new kind and retires the old.
- **Migrations are data.** A retired kind, item or recipe carries a record: replaced by another id, or removed with a stated effect (the items of one kind become another). Records chain, so a save from any earlier release is brought forward step by step when it loads.
- **Saves record what they were made with:** the content version, the directory of packs and ids they use, and the map. A save is loaded into the current content, migrated, and checked by the same validation as a snapshot (no overlaps, every structure supported). Its hash differs from what the old version would have computed, which is fine: determinism is within a session.
- **State layouts are versioned.** The saved state of each component carries a schema version, and new fields are only added at the end with a default, so old saves still read. The attributes of the effects component are such a layout; the effects themselves are logic and are free to change. An engineer writes an upgrader only when a layout changes in some other way: this is the one place where a patch needs engineering.
- **Maps** follow the same idea: the baked terrain of a released map is frozen. A patch that has to change it ships a new map version, and a save whose structures would no longer be valid on it refuses to load, with a list of the problems.
- **Live multiplayer** still needs identical content and map in every peer, which the handshake enforces. The golden replays of the cross-compiler check are pinned to a content version.

## Mods

Modding is in scope, so the table also loads from content that is not ours, and that content is treated as untrusted data.

- **Packs.** Content comes in packs: the base game and each mod. A pack has an id and its own local kind, item and recipe numbers, so mods never collide with each other or with the base game.
- **Content set.** A session uses the base game plus a list of mods in a fixed order, chosen by the host. The set is flattened as described under Lookup. Saves and replays store the pack and local id and are mapped to runtime indices when loaded.
- **Advertised, then checked.** The host advertises the mods required for the game together with the rest of the session information (see Sessions in [Requirements and scale](requirements.md)), so a player can see what is missing before connecting. The hash of the content set is exchanged again at connect time. A client that does not have the host's mods cannot join; how it gets them (a platform workshop, or sent by the host) is open.
- **Data only (agreed).** A mod composes kinds from the components, including the effects component for behavior of its own (see Authored behaviors), and brings art. It cannot bring code: native code would break determinism and is not allowed on every platform. New mechanics that effects cannot express are new components. A bytecode tier is possible later.
- **Art** from mods is loaded at run time by the view. It is not in the hash, so peers that see different art still agree on the simulation.
- **Saves with mods** list the packs they use. Loading without one of them is refused, with the list of what is missing.
- **Updates of a mod** follow the same rules as the base game (free, frozen, versioned), and the editor tool for mod authors enforces them.

## Adding a structure

1. In the editor, a designer duplicates an existing kind or makes a new one and picks its components from the menu.
2. The tool allocates an id, shows the box, ports and sockets in the viewport and checks everything as the asset is saved.
3. The bake and the generated tests run in CI: the kind is placed, removed, saved, restored and hashed.

An engineer is involved only for a new component (a new mechanic) or a new kind of action.

## Open questions

- How clients get the mods a host uses: the host sends the data the simulation reads, and a client plays without the art (see Fetching a mod in [Content assets](content-assets.md#fetching-a-mod)). Still open: how a client gets the art (a platform workshop, or sent by the host), and what each console platform allows for user content.
- What the effects component turns out not to express once real mods are written, and what the per-mod cost readout shows.
- The menu of components, their fixed update order and how many a kind may combine.
- How long migration records are kept.
