# NPC World Evidence

This report covers spawning, geometry, authority, equipment, private-world
lifetime, persistence and original-client verification. It does not treat
locally selected motion parameters as recovered official server constants.

## Original Map Data

The selected original client's embedded `maps/*.tmj` files are compiled without
changing their objects. NPC sid resolution now selects the independent special
entity simulation before the ordinary mob registry.

| Entity | Original region | Rarity | Population |
| --- | --- | --- | --- |
| Crystal | `crystal_room/3/4`, point `(1536,1536)` | Super | One per private room |
| Trader | `desert/8/448`, rectangle `(466.303,347.879)` to `(61512,61480)` | Common | One |
| Oracle | `ocean/4/325`, point `(14168,47760)` | Common | One |
| Titan | `jungle/12/368`, point `(58744,58406)` | Unique | One |
| Assembler | Eight Factory chamber polygons | Difficulty 0,10,...,70 | At most one per chamber |

The map gives fixed spawn points for Oracle and Titan, not a movement-region
radius. Factory chamber polygons and zero-density capacities are retained.
Assembler recipe selection uses the common pool of 20 wiki recipes. Its
rarity uses the existing local difficulty distribution, capped at Super unless
the map supplies a forced rarity. NPCs neither drop loot nor consume hostile
combat budgets beyond their one natural-spawn population slot.

## Recording Geometry

Boundary-checked full entity examples and source hashes are in
[npc-world-geometry.json](protocol/evidence/npc-world-geometry.json).

Oracle is radius 70 in both Ocean and Ocean-2. The existing Factory audit records
Assembler radii 40,48,60,76,120 for Common through Legendary, matching the
existing rarity multipliers. Assembler uses original entity layer 12 in those
recordings.

Trader, Titan and Crystal retain the existing catalog's local base radii:
30,30,40. Trader and Titan keep a fixed body size; Crystal's forced Super tier
uses radius 520. These three sizes are reconstruction defaults, not packet
measurements. The supplied Crystal capture uses a different client build, and
its full entity geometry has not been established here.

## Wiki Behavior and Local Parameters

The English pages [Trader](../reference/wiki/en/mobs/Trader.md),
[Oracle](../reference/wiki/en/mobs/Oracle.md),
[Titan](../reference/wiki/en/mobs/Titan.md),
[Assembler](../reference/wiki/en/mobs/Assembler.md) and
[Crystal](../reference/wiki/en/mobs/Crystal.md) establish invulnerability and
the distinct movement roles. Oracle rejects external pushes and mob effects.
Trader may be pushed by mobs. Titan kills hostile mobs through body contact.
Assembler and Crystal are stationary.

NPCs have a distinct entity kind, with no hostile-mob targeting or loot path.
Incoming health changes and debuffs are rejected. Bodies participate in existing
collision broad phases; Oracle, Titan, Assembler and Crystal are fixed, while
Trader can retain an external body impulse. Native mob IDs remain unchanged.

The following are **LOCAL-CHOICE** until additional original recordings establish
their values:

| Parameter | Current choice |
| --- | --- |
| Menu authority reach | NPC display radius plus 200 units, with line of sight |
| Crystal Room reach | Anywhere in the owner's room, matching the room wiki |
| Trader drift speed | 55 units/s |
| Oracle drift speed | 18 units/s |
| Oracle fast reposition speed | 180 units/s |
| Oracle drift between repositions | 30-60 seconds |
| Titan drift speed | 25 units/s |
| Trader/Titan direction changes | Every 2-7 seconds, curved heading |
| Titan roaming limit | 350 units from original spawn point |
| Oracle roaming limit | Original polygon; 350 units from a point-only spawn |
| Assembler recipe/location cycle | 20 minutes, then normal spawn delay |
| Titan contact damage | Lethal true damage against hostile mob bodies |
| Ambient NPC chat interval | 30-60 seconds |
| Ambient NPC chat listener radius | 1800 units |

Oracle alternates sine drift with straight travel to a random clear point in
its spawn region. Point-only regions use the explicit local 350-unit leash.
The wiki's periodic fast Oracle reposition and exact NPC speech timing do not
have calibrated numerical laws. These defaults should not be counted as
official motion or lifetime agreement.

## Equipment and Allied Effects

Trader equips eight Coins, one at each Common through Super tier. Titan equips
ten randomly selected, unclaimed Unique petals, excluding the nine types listed
on its wiki page. The account store supplies the globally forged type set; only
affected Titan slots are replaced when that set changes. Admin-issued Unique
petals do not alter this pool.

Equipment uses the original native flower equipment fields. Non-passive petals
are independent entities linked to their NPC owner. Orbit motion uses the same
spring, rarity attributes and copy rules as player petals, with the existing
32-copy capacity bound. Mimic resolves its circular predecessor and uses its
rarity, copy count and stackability rules. Wearable equipment is rendered by the
original client rather than duplicated as orbit entities.
Interest selection retains the parent NPC whenever one of its petals is
visible, including when the body is outside the viewport.

Titan's Rose/Dahlia heal nearby flowers, Shell adds shields, Monstera supplies
the strongest nearby healing aura, and Yggdrasil enters the existing authoritative
revival lifecycle. Their amounts and timers come from the native rarity catalog
and the existing petal behavior rules. Powder affects movement, Faster/Yin Yang
affect rotation, and Uranium sets the original poison appearance. Offensive petal
contact is suppressed; Titan damage remains body-only. NPC-specific orbit and
ally-effect parameters have not been independently calibrated from recordings.

Trader, Oracle and Titan emit their complete wiki ambient line sets through the
native NPC chat and speech-bubble variant. Oracle emits one of its three dedicated
prophecy lines after a committed Super craft. Crystal and Assembler have no
ambient lines in these source pages.

## Private Crystal Room

[Crystal Room](../reference/wiki/en/areas/Crystal_Room.md) states that each player
has a private room. `WorldRouter` therefore shares immutable map geometry while
allocating a distinct `WorldInstance` per account. The resource identity remains
`crystal_room` for the original renderer and transfer records. An internal
`crystal_room:<account>` route is inaccessible through public/admin map selection.

An account retains its private world during physical reconnect and while the
return's source projection is still needed. The destination baseline receipt
completes the transfer and marks the room for retirement; the next router step
destroys it after all world/projection jobs have joined. Resetting the document
or selecting a different home map also retires the private room. Failed entry
reservations reclaim an unowned allocation. These paths do not change the
account's last main map or create an inventory owner.

`world_continuity_test` checks all five natural NPC types, eight chamber slots,
forced rarities, recipe identity, immunity, live-controller proximity, equipment
orbits, Mimic copies, Titan healing/revival and native chat events.
`world_transfer_test` checks per-account isolation, shared immutable geometry,
public-route rejection, source retention until projection receipt and targeted
retirement. The map compiler suite checks all 29 resources and 24 enabled
directed static edges.

## Economy And Persistence

The frozen original Wasm is the authority for selection gates, account energy
and recipe IDs. [Native NPC Protocol](protocol/npcs.md),
[reviewed mappings](protocol/npcs-52618cae.json) and
[runtime samples](protocol/npc-runtime-52618cae.json) retain the binary identity,
reader/writer functions and executed probes. Wiki differences do not override
the selected client's actual controls.

Trader consumes one unequipped eligible petal and produces one Coin of the same
rarity. Its per-account cooldown is 24 hours from a committed trade. Oracle
consumes `7,11,19,34,65,128,253,2503` petals at Common through Super to produce
one petal of the next rarity, with a 28-minute per-account cooldown. The native
Square exception always costs five; Basic is excluded. These operations use no
crafting probability or pity state.

Crystal awards `1,5,50,500,10000,500000,50000000,5000000000` XP per petal at
Common through Super. The original selection excludes types
`1,4,94,104,108,118` and rarities above Super. Account energy follows the native
calculation, where `xp` is cumulative experience and `debt` is prior absorption:

```text
debt = trunc(anchor_debt * 2 ** (-(now - anchor_time) / 43200))
capacity = max(1, trunc((xp - debt) / 20))
available = capacity - debt
```

An absorption commits only if its entire XP value fits the available capacity.
It consumes the selected unequipped petals, adds XP and stores the new debt with
its anchor time atomically. The profile sends that stored pair, allowing the
original client to calculate energy, previews and rarity eligibility itself.
Sending a decayed debt with an old timestamp would incorrectly decay it twice.
The twelve-hour half-life and 5% capacity are native observations, not local
balance choices.

Assembler uses all twenty original `f761` recipes in their native order. It
accepts only the currently reachable machine's recipe and rarity, and supports
atomic batch counts. There is no account operation cooldown. The original UI
requires clicking its output card to collect the result before the next
assembly; this is an original UI state, not a server delay. Fragment is type94
(Mjolnir at Unique), distinct from type111 Dust.

SQLite stores NPC state in `npc_accounts` and `forged_uniques`. The host keeps
NPC replay results in the same process cache as the associated economy request.
All operations run in transactions with reliable-request idempotency,
equipment reservations and integer bounds. A rejected request leaves balances,
cooldowns and ownership unchanged.

### Forged Unique Ownership

`forged_uniques` has one owner per petal type. A successful forge consumes five
Super petals, transfers that separate ownership and refunds the prior owner
four Super petals. The displaced profile version changes immediately; equipment
is trimmed only when it exceeds the prior owner's remaining ordinary Unique
copies. Active sessions receive the updated inventory and equipment.

Player inventory combines ordinary balances with forged ownership for display
and equipment. Admin APIs and the grant tool operate on ordinary balances only.
Admin-issued Unique copies neither claim nor release a forged petal, do not
change Titan's equipment pool and survive forged ownership displacement.
Ordinary crafting or assembly cannot consume forged ownership.
The offline grant tool also reconciles equipped copies against combined
ordinary and forged ownership in the same transaction when reducing a stack.

Each type has a persisted global reforge deadline, projected through native
field117. Session requests receive the wiki's random 0-5-second delay before
settlement, with NPC reach, life and world rechecked. The exact official
frequency estimator is unknown. The **LOCAL-CHOICE** cooldown is fourteen days
for a first forge; later deadlines use half the interval since the previous
forge, clamped to one hour through fourteen days. This implements the stated
limits without claiming the official estimator.

## Validation And Remaining Boundaries

`world_npc_store_test` covers cooldowns, absorption thresholds and recharging,
all recipes, repeated/batch operations, idempotency, provenance, admin edits,
displacement refunds, restart persistence, concurrency and overflow rollback.
`world_npc_session_test` covers live-controller/range/life authority, delayed
forging, original equipment ownership links, effect flag composition, sparse
updates, NPC speech and view reconstruction. The native wire test passes actual
C++ writer fixtures into the original Wasm readers and result handlers.

`node tools/client/npc-test.mjs` uses an isolated database and the untouched
original menus. It has completed all five actions: Common Rock to Coin;
seven Common Rocks to one Unusual Rock; five Super Rocks to a separately stored
Unique; two immediate Assembler exchanges after collecting the original result
card; and Crystal absorption with exact inventory, XP and debt checks. It also
verifies the native one-day/28-minute cooldowns and private Crystal resource.
The Crystal check absorbs both a Common and a Super Rock; the Super consumes
one petal, adds 5,000,000,000 XP and changes the original energy display from
100% to 90%. The resulting native screen is retained as `absorb-energy.png`.
No browser errors, external requests or unsupported command types were seen.
Screenshots and the structured report are written under `reports/local/npc`.

The complete native CTest suite passes all 47 tests. JavaScript unit tests pass
all 75 cases, recording decoders pass all 196 cases, and the map compiler passes
all seven cases. The grant tool passes all 15 cases, including mixed ownership,
equipment reconciliation, rollback and overflow. Original-Wasm NPC protocol
probes pass nine cases, and the codec probe passes 500 original samples.

The numerical motion, interaction reach, unmeasured body sizes and Assembler
lifetime choices above remain uncalibrated. Oracle shop predictions require a
shop rotation backend, which this repository does not have; that behavior is
not implemented. Titan's Unique Mark interaction and consequent Hel transfer
are not implemented by the current shared petal backend. External Corruption
appearance changes for NPCs are also not implemented here. The supplied Crystal
recording belongs to a newer client build and is not decoded with the frozen
build's packet layout.
