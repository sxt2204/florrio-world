# Native NPC Protocol

The frozen build is `52618caec8c835bda88ce34c17aa6214ef3f7f84`; SHA256 is
`049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42`.
The reviewed mappings are in `npcs-52618cae.json`. Execute
`node tools/client/npc-protocol-probe.mjs --writer-fixtures build/world/native/world_npc_wire_test`
to regenerate `npc-runtime-52618cae.json`.

The probe adds exports to the original Wasm. Every other section retains its
original SHA256. It executes native ECS readers, account parsing, result handlers,
recipe initialization, mob factories, petal factories and the original petal
exporter. Its environment imports are explicitly allowlisted; no main loop,
browser, network or replacement client UI runs.

## Panels And Messages

The followed player's existing field53 effect flags select the Trader64,
Oracle128, Titan256 and Crystal512 panels. Field54 contains the Assembler's
optional recipe byte and rarity varuint. Clearing these fields closes the
original menus. Existing poison, underground and second-chance bits coexist.

Field117 writes the native world's Unique cooldown array. Its indexed tags use
positive delta XOR1, index `petal type + 1` in 1..119, unsigned64 LEB128 expiry
values and terminator1. Expiry values compare against Unix seconds.

| Operation | Request | Request Payload | Result | Result Payload |
| --- | --- | --- | --- | --- |
| Trader | 50 | descriptor | 25 | packed bool |
| Oracle | 58 | descriptor | 23 | packed bool |
| Titan | 59 | descriptor | 74 | packed bool |
| Assembler | 29 | recipe byte, rarity varuint, repetitions varuint | 34 | packed bool, recipe byte, rarity varuint, repetitions varuint |
| Crystal | 66 | selected count varuint, observed count varuint, descriptor | 98 | absorbed count varuint, descriptor, packed bool |

Byte reads and subsequent reliable headers align after packed boolean reads.
Tests execute the actual C++ writer output through the original dispatcher and
check successive boundaries. Effectful result cases verify native busy/outcome
state, including the Titan's five-second minimum result animation.

NPC speech uses original chat command76, local channel0 and localized message
variant1. The client selects the translated line using the supplied key and
integer argument. Sender-name variant1 contains a mob descriptor, which selects the
original NPC name and green RGB126,239,109. The ordinary optional overhead bubble
uses world position, native map-region handle and attached NPC entity handle.
The initial system flag stays false; true selects the native red system style.

Profile extensions8/9 contain optional f64 Trader/Oracle timestamps. Extension16
contains optional f64 Crystal anchor time followed by signed ZigZag64 debt.
The probe verifies those fields and their explicit clearing through f2545.

## Native Assembler Recipes

The native f761 initializer returns twenty recipes, in the order below. Inputs
and outputs have the selected rarity. Type94 is Fragment, becoming Mjolnir at
Unique; it is unrelated to type111 Dust.

| ID | Inputs | Outputs |
| --- | --- | --- |
| 0 | 9 + 69 | 95 x2 |
| 1 | 55 + 69 + 79 | 101 x2 |
| 2 | 79 | 26 |
| 3 | 26 | 79 |
| 4 | 48 x10 | 13 |
| 5 | 49 | 22 x2 |
| 6 | 99 | 22 x2 |
| 7 | 22 + 39 | 99 |
| 8 | 77 | 3 x15 |
| 9 | 3 x100000 | 77 |
| 10 | 21 x3 | 96 |
| 11 | 17 + 55 | 100 |
| 12 | 5 + 2 | 38 |
| 13 | 29 + 94 + 79 | 71 |
| 14 | 69 x3 | 69 + 33 |
| 15 | 69 | 94 |
| 16 | 98 x2 | 94 |
| 17 | 21 + 2 | 14 |
| 18 | 106 x10 | 37 |
| 19 | 94 x20 + 98 | 109 |

## Rendering And Sparse Rarities

Native mob factories62/64/66/75/84 render Trader, Oracle, Titan, Assembler and
Crystal. Trader and Titan render their original flower bodies but do not create
their orbiting petals; the server projects ordinary native petal entities.
Crystal draws its own energy through the existing account energy calculation.

The original f7000 exporter reproduces all archived `petals.jsonl` rows exactly.
It removes unchanged keys relative to the preceding complete rarity. Empty
Unique rows therefore retain runtime behavior. Tests instantiate the actual
petal factories at rarities7/8/9 and compare resolved scalar methods for
Assembler output types. Fragment94 has its distinct Unique factory, one copy,
8000ms reload and explicit tooltip. Antennae100 retains scalar behavior while
overriding its Unique controls descriptor and vision tooltip. Definition
availability is independent of droppable/shoppable flags.

The protocol probe establishes native parsing and destination state. Server
placement, routing, inventory permissions and persistence require server tests;
visible panel interaction and appearance require the browser test.
