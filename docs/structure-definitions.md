# Structure definitions and references

How a kind of structure is defined and how it is referred to, from authoring in the editor to a command on the wire. This is design only: nothing here is built. The requirements it serves are in [Requirements and scale](requirements.md), and what is proposed rather than decided is marked as such.

The short version: a kind is a row in an immutable table, and every reference to it is a small integer. A reference to a kind and a reference to a placed structure are different things and are stored differently.

## Defining a kind

- **Authoring.** A designer makes one editor asset per structure. It holds the simulation fields and the art (mesh, material, icon, sounds). A bake step extracts only the simulation fields into an integer-only binary table; the art goes into a separate runtime asset keyed by kind id. The core never sees a `UObject` or a string: names exist for people and tools only.
- **Permanent id.** Every kind has a number that is never reused or renumbered. A registry file in source control maps name to id, and the bake fails on a duplicate or on the reuse of a deleted id.
- **Lookup.** Ids are allocated sequentially, so the table is a plain array indexed by id; there is no map. A retired kind stays as a tombstone row: it cannot be placed, but old saves that contain it still load.
- **What a row holds.** The row is small and uniform:
  - the box (width, depth and height in whole meters) and the stacking rule;
  - the behavior id and an index into that behavior's parameter table;
  - ports: a position on the box, one of six directions and a type;
  - sockets: the surfaces others can stand on, with tags;
  - the work area, the build cost and the actions an avatar can take on it.
- **Behavior parameters** live in a separate table per behavior (a producer table, a storage table, and so on), not in one struct with a field for everything. A new behavior adds a table and leaves the others alone.
- **Related tables.** Items, recipes and tags are tables with permanent ids too. A recipe set lists recipe ids; a producer's parameters point to a recipe set.

## Validation

Everything is checked when the table is baked and again when it is loaded, because a file from a client is not trusted:

- ids are unique and every id a row refers to exists;
- sizes are whole meters and the slope of an incline is at most 1:2;
- ports lie on the faces of the box and sockets inside it;
- parameter ranges cannot overflow the integers they are used in;
- the height of a kind is within the build height.

## The content object

The loaded table is immutable and is passed to the simulation rather than held in a global, so tests can use several content sets. No pointer into it is ever stored in state. Its hash is exchanged at connect time and recorded in replays and snapshots, and a snapshot refuses to load into different content (see [Requirements and scale](requirements.md)).

## Referring to a kind

| Where | What is stored |
| --- | --- |
| State (the header of a structure) | The kind id, 16 bits |
| A place command | The kind id |
| The view | The art table, keyed by kind id; a tool checks that every kind has art |
| Code | Rarely by name: behaviors find what they need through the data (roles, tags). Tests and bots use constants generated from the registry |

## Referring to a placed structure

| Where | What is stored |
| --- | --- |
| Commands (remove, interact, place on a support) | Entity id plus generation |
| Links, parents and child counts inside the state | The plain entity index |

- **Why two forms.** A command is made from what the player saw and runs later, so its target may be gone or its slot reused: the generation makes that fail the same way on every peer. Inside the simulation the rule that no structure is ever unsupported means a reference never dangles, so the index alone is enough.
- **Never by position.** Remove and interact name an id. A position is ambiguous once things stack, and the client's trace already has the id.
- **Width (proposed).** A `u32` with 24 bits of index and 8 of generation. A stale reference lives for a few ticks, so the generation wrapping is not a practical risk.

## Changing content over time

- Renaming a kind and changing its art are free: neither is in the hash.
- A balance change alters the content hash. Saves still load, since state holds no stats; replays and live multiplayer need identical content, and the handshake enforces that.
- The golden replays of the cross-compiler check are pinned to a content version.

## Adding a structure

1. Copy an asset and fill it in.
2. Allocate an id from the registry.
3. Save: the bake and the validation run, and the generated tests place, remove, save, restore and hash it.

A genuinely new behavior is code. Everything else is data.

## Open questions

- Who defines structures, designers in the editor or programmers? That decides how much validation and tooling the editor asset needs.
- Must saves survive patches? If so, a kind that changes meaning needs a migration note or a new id.
- Is modding in scope? If so, the table loads from user content, which raises how strictly it must be validated.
