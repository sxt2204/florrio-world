# Pyramid Map Generation Evidence

The server uses the original `52618cae` Pyramid generator's seed, topology,
wall geometry, spawn bands, and portal coordinates. It does not modify the
client's rendering or add a map overlay.

## Sources And Reproduction

- Original artifact: `reference/52618cae/client.wasm`.
- SHA-256: `049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42`.
- Generator: Wasm function 464. Map-kind lookup: function 802 (`pyramid` = 20).
- Collision polygons: `reference/52618cae/embedded/tiles/tileset.tsj`,
  local tile IDs 120 through 123.
- Runtime extraction:
  [pyramid-map-audit.mjs](../../tools/client/pyramid-map-audit.mjs).
- Frozen results:
  [pyramid-map-audit.json](evidence/pyramid-map-audit.json).

Run from the repository root:

```sh
node tools/client/pyramid-map-audit.mjs --check docs/protocol/evidence/pyramid-map-audit.json
ctest --test-dir build/world/native -R world_pyramid_map --output-on-failure
```

The Node probe adds two function exports to a copy in memory. It asserts that
every other Wasm section remains byte-identical. It executes the original
generator with seeds 1 and 77, retaining every invoked import. Both runs invoke
no imports. No network or browser runtime is involved.

The frozen collision hash is computed from the original generator's wall GIDs
and the extracted tileset, independently of the C++ generator. The native test
compares every server collision vertex through that hash, checks the graph
recovered from collision sweeps, and compares spawn metadata to the probe.
During initial verification, all 3,969 server wall GIDs also matched the
executed original generator for each of the two seeds, with zero mismatches.

| Seed | Nonempty Wall Tiles | Collision SHA-256 |
| --- | ---: | --- |
| 1 | 3066 | `bf372e59c2d9a8f1f8029b1ad18caf731b4984f5a1c7def4eba7fa2a2acdcf44` |
| 77 | 3066 | `6739de502294c7fae542d7a358d397e3df6a91b4f8486cd0faf4f47305ee0f8f` |

## Observed Generator

The complete map is 63 by 63 tiles at 512 world units per tile. The room
lattice is 15 by 15. Its entrance root is lattice coordinate `(7,14)`.
The generator uses loop-erased random walks to form a Wilson spanning tree,
then adds two missing undirected edges. All 225 rooms are connected by 226
links.

The random state is the zero-extended 32-bit map seed. Each draw updates an
unsigned 64-bit state as follows and returns its upper 32 bits:

```text
state = state * 6967375561658067861 + 3285789864881318194 (mod 2^64)
```

The original consumes 3,969 draws for floor variants before it shuffles the
225 rooms. The server preserves those draws even though floor art is rendered
by the client. Shuffling includes the final one-element draw. Walk direction
values are west, east, north, south; boundary directions are retried.

Room centers are `((4*x+3)*512+256, (4*y+3)*512+256)`. Collision comes from
GIDs 121 through 124 and their Tiled diagonal, horizontal, and vertical flips.
Tile polygons are scaled from 256 to 512 units. Rounded corners and the narrow
entrance passage use the original vertices.

## Observed Spawn Templates

Function 1291 computes unweighted graph distance, starting at 1 for the
entrance root. No additional crossroads cost occurs in this artifact.
The regular spawn template groups rooms by:

```text
difficulty = floor(distance * 1.3 / 5) * 5
density = 1.3 * clamp(1 + (difficulty - 40) / 10, 1, 10)
capacity = region_area * density / 700000
```

Each room contributes a 1,536 by 1,536 rectangle beginning at
`((4*x+2)*512, (4*y+2)*512)`. A band is a disjoint union of those rectangles,
not the enclosing bounding box. Sampling selects rectangles uniformly before
the existing collision-safe placement check.

The original choices are Mummy Beetle (77), weight 10; Tomb (79), weight 1;
Nazar Beetle (67), weight 1. The deepest difficulty band receives a separate
Pharaoh Beetle (78) template with weight 1, forced Super rarity (7), and
capacity 1. Its geometry consists of the 512 by 512 center tile of every room
in that band. It does not select a single farthest room.

Runtime extraction offsets, relative to the generated wrapper:

- `+388`: number of spawn-region objects; `+396`: vector of object pointers.
- Region `+4`: triangle count; `+12`: triangle data.
- Region `+40`: geometry area (`f64`).
- Region `+56`: raw capacity (`f32`); `+60`: difficulty (`f32`).
- Region `+68`: pool size; `+76`: pool pointer. Choices are 16 bytes:
  type at `+0`, weight (`f64`) at `+8`.
- Region `+104`: forced rarity; `+105`: maximum rarity. The absent value is 255.

The server retains the Pharaoh's true geometry area and an explicit
one-mob capacity override. Existing maps retain their previous capacity rules.

## Observed Map Drop Template

The generated wrapper contains one `spawn_drops` record: count at wrapper
`+36`, record vector at `+44`. The record is 64 bytes.

| Record Offset | Observed Value | Meaning |
| --- | --- | --- |
| `+0` / `+8` | 2 / triangle pointer | Full-map geometry |
| `+12..+24` | 0, 0, 32256, 32256 | Bounds |
| `+28` (`u32`) | 5 | Drop count capacity |
| `+32` (`f32`) | 0 | `min_interval` |
| `+36` (`f32`) | 300 | `max_interval` |
| `+40` (`f32`) | 300 | Initial state field |
| `+48` (`f64`) | 1040449536 | Geometry area |
| `+56` (`u8`) | 0 | `once` |
| `+59` (`u8`) | 1 | Map discriminant |

The generic `spawn_drops` branch in the same generator establishes the field
names: original string address 385651 (`min_interval`) writes record `+32`;
385638 (`max_interval`) writes `+36`; 397952 (`once`) writes `+56`.
Type string 381310 (`map`) sets discriminant `+59` to 1. The generic count
calculation writes `max(1, trunc(area*density/700000))` to `+28`; the Pyramid
branch overrides that count with 5. Thus `+28=5` is not a petal type.

The interval labels and numerical values above are observed in the original
artifact. Treating `+40` as the initial countdown and sampling subsequent
intervals uniformly is the server's interpretation of the spawn template;
the client artifact alone does not observe the remote server's timer loop.
The probe records raw values so this boundary remains reviewable.

## Observed Portals

The Desert object `desert/4/458` is `to_pyramid` at `(22528,13550)`, targeting
`pyramid` / `to_desert`. Pyramid returns through `to_desert` at `(16384,32128)`,
targeting `desert` / `to_pyramid`.

The Pyramid respawn bounds are `(15872,31616)` through `(16896,32640)`.
The source rectangle extends below the map; its actual spawn point is 128
units above the southern boundary and inside the narrow entrance corridor.
The runtime router generates Pyramid before registering the existing Desert
warp edge, and the client receives the same map seed used for server geometry.

## Sand Shifts And Map Ownership

The current English Pyramid main text specifies a two-hour reset interval.
Its gallery caption still says one hour; the implementation follows the main
text. The selected recording contains no warning-to-reset transition, so it
cannot establish either interval or the warning duration. The server currently
waits 10 seconds after setting the native changing flag. This duration is an
explicit reconstruction default.

At reset, the server generates a new seed and replaces both maze collision and
spawn bands together. Every retained player body, including a disconnected
body or a corpse, moves to the entrance. Life identity, health, death state,
equipment and account authority are preserved. Movement, attack, defense and
portal charging are cleared. The router disarms entrance overlap until the
player leaves the portal, preventing an immediate return to Desert.

Ordinary mobs, summons, projectiles and drops are erased. Living wild Super
mobs survive, as specified by the English Wiki's explicit Super exception,
and move to compatible rooms in the deepest band. Surviving Pharaohs count
toward the new one-boss spawn slot, preventing a duplicate boss. The next Map
spawn starts with the extracted 300-second initial countdown.

Map ownership belongs to an account in the current Pyramid instance. A Map
touch unlocks only that account, never creates an inventory item, and bypasses
Magnet and pickup talents. A pooled socket reconnect keeps ownership; leaving
the run, transferring out, session expiry or a sand shift clears it. The Map
is projected using the original special-drop descriptor and native minimap
key, which is the map region entity handle rather than the maze seed, documented
in [pyramid-protocol.md](pyramid-protocol.md).

`tests/native/pyramid_lifecycle_test.cpp` covers reset cleanup, retained life
and death state, held-input clearing, Super survival, Pharaoh capacity,
entrance disarming, natural Map spawning, touch collection and reconnect
ownership. Illumination uses a lazily rebuilt spatial index shared by
acquisition and visibility queries; it does not scan every light for every mob.
