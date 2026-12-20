# Pyramid Visibility And Map Protocol

The server uses the frozen client's existing darkness, light sources, Map drop,
minimap gate and changing-map text. No client drawing, overlay or replacement UI
is added. Maze generation and portals are documented in
[pyramid-map.md](pyramid-map.md); mob behavior is documented in
[pyramid-mobs.md](pyramid-mobs.md).

## Sources And Reproduction

The selected original artifact is `reference/52618cae/client.wasm`, SHA-256
`049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42`.
The protocol probe executes original functions 2418 and 2371 with added exports
only. Those direct decoders invoke no imported functions. A separate full snapshot
replay invokes the original constructor 1514 and world consumer 1568, with
environment queries stubbed and memory copies implemented locally. Every
non-export section remains byte-identical. Renderer evidence is separately
checked against the original WAT instruction sequences; the full scene renderer
is not executed by this probe.

```sh
node tools/client/pyramid-protocol-audit.mjs --check docs/protocol/evidence/pyramid-protocol-audit.json
python3 tools/recording/audit/pyramid_protocol.py --output /tmp/pyramid-recording-protocol-audit.json
```

The native evidence is retained in
[pyramid-protocol-audit.json](evidence/pyramid-protocol-audit.json).
The recording audit uses `data/local/recording/Pyramid/events.ndjson`, SHA-256
`3642c8b962843a59c0c141497da28d40f66fbe1087de08687011a408ec9a3a51`,
and its actual build `f7110071a60f81ca27e12ce7fd823fc74b22eb96`.
Its partial-layout and boundary checks are stated in the retained
[recording report](evidence/pyramid-recording-protocol-audit.json).
That audit also checks the same lighting constants in the actual recording
client's function 2017 (SHA-256
`895142b273568fad13afc2a89ae86375c1bd56dd8588814954e9a00a562b9a43`).
These are original-client constants, not values fitted from video pixels.

Rules are corroborated by the archived English
[Pyramid](../../reference/wiki/en/areas/Pyramid.md) and
[Map](../../reference/wiki/en/world/Map.md) pages, then the Chinese
[Pyramid](../../reference/wiki/zh/areas/金字塔.md) and
[Map](../../reference/wiki/zh/world/地图.md) pages. No struck-through or
outdated claims are used.

## Native Darkness And Light

The original Pyramid generator sets `mapAST+139` to true (`wrapper+151`).
Function 2421 checks that byte before maintaining its light-source cache and
applying the native scene mask. The maze's dark walls remain visible; unlit mobs
are hidden by the existing renderer.

The original Pyramid recording also transmits ordinary unlit mobs outside the
player's light circle, including complete entity records and continuing position
updates. Darkness is not a network entity cutoff. See the packet and synchronized
video witnesses in [pyramid-visibility-recording.md](evidence/pyramid-visibility-recording.md).
This establishes viewport-style transmission, without recovering the official
AOI's exact dimensions or padding.
The reconstruction uses the same AOI selection as other maps for both baselines
and deltas, with no extra illumination filter on ordinary mobs.

Function 2421, instructions 11525 through 11687, classifies live entities and
computes the light radius. Offsets below use the selected entity layout:
player `+68`, petal `+72`, radius `+76`, drop `+88`, mob `+100`.

| Source | Native Base Radius |
| --- | ---: |
| Player, identified by entity flags `+57 & 2` | 200 |
| Summoned mob, identified by mob flags `+14 & 1` | 150 |
| Bulb petal ID 55, Common through Super (`rarity 0..7`) | `200 + 100 * rarity` |
| Bulb petal ID 55, Eternal and higher (`rarity >= 8`) | 2000 |
| Uncollected drop, `drop+12 & 1 == 0` and `drop+36 == 0` | 25 |
| Portal, identified by entity flags `+59 & 8` | 200 |

Other ordinary mob and petal entities do not create a light. The source must
have a transform and the required component flags; an entity with a health
component whose amount is zero is excluded. Each source's base is extended by
its effective body radius:

```text
radius = base + currentBodyRadius * radiusComponent[92]
currentBodyRadius =
    radiusComponent[16]                              when not interpolating
    previous + (current - previous) * clamp(dt/120ms) otherwise
```

`radiusComponent+92` defaults to 1. The original mask circle adds a further
25 units and multiplies by the client's appearance/pulse factor:

```text
drawnRadius = (radius + 25) * animationMultiplier
```

Function 2421, instructions 12770 through 12842, varies the pulse between
1 and 1.1 and fades new/disappearing sources. The server's gameplay illumination
test uses the nominal radius with the 25-unit fringe and omits that
cosmetic pulse. Bulb sources use each enabled petal's actual orbit position.
Bulb's catalog aggro range is a separate parameter and is not a light radius.
The effects scalar at selected field 57, recorded field 104, is also not a
light radius.

The source cache is available for read-only native browser verification:

| Global Address | Meaning |
| --- | --- |
| 5319092 | Control-byte pointer; a slot below 128 is occupied |
| 5319096 | Pointer to 28-byte source entries |
| 5319100 | Source count |
| 5319104 | Hash table mask |

Each entry contains handle `+0`, world X/Y `+4/+8`, computed radius `+12`,
animation multiplier `+16`, present byte `+20`, and appearance alpha `+24`.
Function 2421, instructions 17901 through 17917, passes
`entry[16] * (entry[12] + 25)` to the original circle primitive.

## Map Drop And Minimap

A Map drop is the native loot descriptor outer variant 1 followed by special
enum 0, logical bytes `01 00`. Function 2371 stores enum 0 and variant 1;
function 5356 selects the Map drawing and localization `Drops/map`.
The native probe verifies the special descriptor reader's consumed length
and stored variant. The drop is not represented as a petal or inventory item.

The Map unlock is an independent server command, not an entity view flag:

```text
varuint(52), u32(currentRegionEntityHandle)
```

Here `u32` is the normal protocol writer's rotate-left-17 encoding. Function
2418, instructions 19193 through 19276, reads four bytes, rotates left 15,
then stores the decoded key at `rendererOwner+25040` and sets
`rendererOwner+25044` to 1. The dispatcher receives the world consumer's argument
plus 8, so `rendererOwner` is `u32(dispatchWorld+1388)` or
`u32(queueWorld+1396)`. It is distinct from the ECS component owner at
`queueWorld+1388`.

The snapshot command tag is `tick+1`. The complete snapshot replay verifies
baseline revocation, pickup, newer revocation and suppression of duplicate/older
snapshot commands through function 1568, including the original owner lookup.

Function 2242, instructions 8232 through 8255, reveals the minimap if the
present byte is set and its stored key equals `u32(u32(regionComponent)+28)`,
the region's owning entity handle. The extra dereference matters:
`regionComponent+28` is the maze seed, which is a different value. Otherwise it
respects the map's own `minimap` property (`mapAST+133`); the Pyramid property is
false, producing the native black minimap and `?`.

Sending command 52 with the bitwise complement of the region handle revokes
the equality match. The probe checks grant, revoke and repeat transitions for
handles 32771, 65539, 98307 and `0xffffffff`. A fresh baseline also revokes the key
when the player lacks a Map, including reentry into an unchanged maze.

Only the player touching the Map receives its region handle key. Magnet and Magnetism
do not attract or collect it. Leaving Pyramid or changing the maze clears the
server's ownership. A reset or subsequent Pyramid baseline explicitly revokes
the native handle match; the region handle may remain unchanged across mazes.
These ownership rules come from both archived Wiki pages; the client command
itself carries only an entity handle.

## Sand Warning And Reset

The selected entity field 41 sets the current region's changing byte at
`region+40`; recorded build `f7110071` uses field 42 instead. Function 3969,
instructions 3618 through 3622, consumes its low bit, then uses
`UI/Map/Changing` at instruction 3789. The Pyramid localization supplies
the existing "The sands under you are starting to shift..." text.

The archived English page's main mechanics section says two hours; its older
gallery caption says one hour. The server uses the main section's two-hour
interval. The recording audit does not observe a complete reset or a
changing-byte transition, so neither the reset interval nor warning duration
is claimed as measured from this recording. The warning delay is an explicit
server setting. Reset moves players to the entrance, changes the shared map
seed, clears their Map ownership and rebuilds map entities.

## Native Browser Acceptance

Run `node tools/client/pyramid-test.mjs` against the built development host.
It creates an isolated account database and exercises the original guest,
Ready, Desert portal and Map pickup UI. Fixtures only arrange server
state; the observer reads native memory, labels and final canvas pixels without
writing client state or adding drawing.

The 2026-12-15 acceptance run verified these five stages, with screenshots and
state in `reports/local/pyramid/`:

- Entry draws the original black minimap with `?`.
- An Epic Bulb creates native radius 505 (base 500 plus body radius 5), and
  increases measured stationary scene brightness from about 90 to 138.
- Touching a Map stores region handle 32771. The original minimap reveals the
  maze, increasing its bright wall pixels from 64 to over 1,600.
- Leaving and reentering the unchanged maze revokes the Map. Another pickup
  unlocks it again.
- The native sand warning appears, then a new maze seed arrives. The player
  keeps the same life, returns to `(16384,32128)`, remains in Pyramid, and sees
  the original locked minimap again. No page errors or external requests occur.

The Map check inspects the final minimap pixels as well as the native key.
The shared text observer retains labels in reused offscreen canvases, so an
old cached `?` label alone cannot establish what is currently visible.
The entrance position is checked immediately after regeneration, before the
original mouse movement resumes toward the cursor as the camera clamps at the
southern boundary. The native lifecycle test separately verifies held-input
clearing and entrance disarming with no subsequent movement commands.
