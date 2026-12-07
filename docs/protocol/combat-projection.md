# Frozen-client combat projection

Current build: `8dc46ade67d906996cddb2913fa0dda2966e98be`, WASM SHA-256 `0c93a1070998824cdc0247f48668a9e05fb21f9280c298257db16b94a0af77bd` (observed 2026-12-07). The original WASM and native rendering remain unchanged. The server emits ordinary world and reliable records; observers only read memory and canvas.

The version definitions are `protocol/builds/*.json`; `server/wire/protocol.hpp` is generated from the selected build, and JS/Python readers use the same definitions. The complete current field dictionary is [projection-fields.json](projection-fields.json). Original comparison evidence is in `reference/8dc46ade/evidence/content-update/`; the protocol, entity and runtime audits are in the corresponding `evidence/` subdirectories. Semantic consumer review takes priority over provisional branch matching.

## Current record boundary

A sparse record is `typed_u32(handle), u8(237), varuint(1), fields..., varuint(1)`. Tags are `(field - previous_field) ^ 1` and must be sorted by the current ID. Minimal full radius/transform installs components1 and7 with header205, or141 for arrival. Its payload is `f32 radius, u8 flags, f32 x, typed_u32 parent, u16 angle, f32 y`. Typed u32 is ROTL17 on the wire; raw masks remain ordinary little endian. Full mask65 is the only audited compound layout.

| Constant / field | Current ID | Payload and role |
| --- | ---: | --- |
| flower_flags / gaze | 19 / 17 | appearance varuint / gaze u8; independent action flags and eye direction |
| slot_flags / slot_recharge / slot_health / slot_index | 13 / 11 / 8 / 10 | u8 / varuint / u8 / u8; preserve health, recharge and disabled semantics |
| petal_descriptor / petal_flags | 6 / 7 | packed type/rarity / u8 |
| health / shield / health_flags | 4 / 5 / 3 | health/shield are normalized u8 fractions; flags mask `0x02` enables native mob health and rarity labels |
| render_layer / render_flags | 14 / 15 | u8 / u8; these meanings were independently checked against consumers |
| position_x / position_y / angle | 29 / 32 / 31 | f32 / f32 / u16 |
| attached_source / petal_owner | 101 / 102 | u32 handles; source attachment and petal ownership are distinct |
| mob_descriptor / mob_flags / mob_state | 68 / 69 / 44 | descriptor / u8 / u8 |
| effect_flags / web_flags | 79 / 100 | u16 / u8; mob_state44 belongs to component9, Web to component27 |
| name / name_metadata | 52 / 51 | C strings; the HUD main name now consumes component+24 |
| loot_descriptor / loot_flags / loot_count | 90 / 91 / 89 | variant descriptor / u8 / varuint; count is not a collector handle |

Use `entity_style_delta`, `basic_appearance_delta`, `player_face_delta`, `mob_appearance_delta`, `petal_appearance_delta` and the health/slot helpers. Flower-shaped mobs require the original flower component as well as their mob descriptor. Passive wearables are drawn by the native flower appearance flags and do not create extra orbit sprites. Dead flowers use layer6, drops10, mobs12, petals15 and living flowers16.

Health presentation uses independently reviewed original consumer meanings: fields3/4/5 are health flags, normalized health and normalized shield. The current [entity audit](../../reference/8dc46ade/evidence/entity/projection-fields.json) records the new instruction ranges and types. The runtime observer follows the separately reviewed current component offsets. Native bytes and original-reader samples are distinct from actual UI acceptance; the current browser report determines whether labels, shields and shrinking bars pass.

## Inventory and visible events

Profile version12 carries 1190 inventory varuints. Index remains `type * 10 + rarity`; type0 is reserved, and type118/rarity9 uses slot1189. The durable pickup transaction commits before the profile update and drop removal. Profile reliable command is69; pickup notice is27.

Hit flash uses `server_command::hit_flash`83 with `u32 handle, u8 intensity`; combat text uses `combat_number`47 with `u32 handle, u8 kind, f32 amount`. Kind0 is damage, kind1 is purple poison (`#ce76db`), kind2 is cyan, and kind3 is pink healing (`#ff94c9`). The current original WASM's f2160 consumes the same `u32 + u8 + f32` boundary. Its exact branch and corresponding old branch are preserved in the complete command inventory; original skip-effects probes cover all six observed kinds in a continuous event stream. The earlier kind1 healing label was incorrect. Lightning arcs use75. Commands precede the corresponding snapshot when needed so a killing hit still has an existing target. Use actual mitigated damage or clamped healing; shield grants and overhealing do not create healing text.

Drop arrival uses header141. Pickup uses the collected flag and updates its transform toward the collector before delayed removal. Renderer fade uses `render_flags`15; render_layer14 is independent. The existing 300ms arrival collection delay and400ms retained presentation are local choices, not official server constants.

## Evidence and validation

Native wire tests check exact current bytes, non-symmetric x/y transform ordering, sparse field ordering, render/owner/mob-state semantics, health fractions and inventory boundaries. Browser validation uses the original WASM and normal socket, with read-only component/canvas checks. The current migration status is recorded in [client-update-8dc46ade.json](../../reports/client-update-8dc46ade.json).

The immediately preceding document is frozen in [this migration baseline](../../reference/8dc46ade/evidence/client-update/baseline-docs/docs/protocol/combat-projection.md). The detailed earlier disassembly, offsets, hexadecimal examples and original recording interpretations are preserved in [the archived baseline document](../../reference/367f7f58/evidence/client-update/baseline-docs/docs/protocol/combat-projection.md). Its f1412/f2108 indices and version11 bytes belong exclusively to the 2026-11-30 build. The immediately preceding `8446a535` documentation is separately frozen under `reference/4b854d78/evidence/migration/baseline-docs/`. Existing recording evidence keeps that identity and is decoded with the old schema.

The complete native command inventory has38 consumer branches; only15 are registered by the application. Fifteen additional boundaries are documented without adding business helpers, and8 remain opaque. These commands have no generic length, so an unsupported command stops decoding. Continuous skip-effects probes cover15 application commands and288 repeated native event records; they do not execute rendering side effects.
