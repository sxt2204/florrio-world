# Frozen-client combat projection

Current build: `367f7f58cf1d58cdab9c5375804f83d84adb471f`, WASM SHA-256 `0eac9565f03db5cb53bd4efb5eeef9625d5ce96ea39e13d19e122f1ab4d31d10` (observed 2026-12-04). The original WASM and native rendering remain unchanged. The server emits ordinary world and reliable records; observers only read memory and canvas.

The current numeric registry is `server/wire/protocol.hpp`; JS diagnostics use `tools/client/protocol.mjs`. The complete current field dictionary is [projection-fields.json](projection-fields.json). Original comparison evidence is in `reference/2026-12-04/evidence/client-update/`, with semantic consumer corrections taking priority over provisional branch matching.

## Current record boundary

A sparse record is `u32(handle), u8(68), varuint(1), fields..., varuint(1)`. Tags are `(field - previous_field) ^ 1` and must be sorted by the **current** ID. Full radius/transform installs components 2 and 7 with header 69, or 71 for arrival. Its payload is `u8 flags, f32 radius, f32 x, u32 parent, f32 y, u16 angle`. Header XOR, full/arrival bits and component IDs are named constants.

| Constant / field | Current ID | Payload and role |
| --- | ---: | --- |
| flower_flags / gaze | 15 / 14 | appearance varuint / gaze u8; independent action flags and eye direction |
| slot_flags / slot_recharge / slot_health / slot_index | 2 / 3 / 4 / 5 | u8 / varuint / u8 / u8; preserve health, recharge and disabled semantics |
| petal_descriptor / petal_flags | 9 / 10 | packed type/rarity / u8 |
| health / shield / health_flags | 11 / 12 / 13 | three u8 fractions/flags; health zero is native death condition |
| render_layer / render_flags | 27 / 28 | u8 / u8; these meanings were independently checked against consumers |
| position_x / position_y / angle | 29 / 31 / 32 | f32 / f32 / u16 |
| attached_source / petal_owner | 44 / 43 | u32 handles; source attachment and petal ownership are distinct |
| mob_descriptor / mob_flags / mob_state | 57 / 58 / 35 | descriptor / u8 / u8 |
| effect_flags / web_flags | 50 / 59 | u16 / u8; mob_state35 is a different component |
| name / name_metadata | 80 / 81 | C strings |
| loot_descriptor / loot_flags / loot_count | 100 / 101 / 102 | variant descriptor / u8 / varuint; count is not a collector handle |

Use `entity_style_delta`, `basic_appearance_delta`, `player_face_delta`, `mob_appearance_delta`, `petal_appearance_delta` and the health/slot helpers. Flower-shaped mobs require the original flower component as well as their mob descriptor. Passive wearables are drawn by the native flower appearance flags and do not create extra orbit sprites. Dead flowers use layer6, drops10, mobs12, petals15 and living flowers16.

## Inventory and visible events

Profile version12 carries 1190 inventory varuints. Index remains `type * 10 + rarity`; type0 is reserved, and type118/rarity9 uses slot1189. The durable pickup transaction commits before the profile update and drop removal. Profile reliable command is24; pickup notice is79.

Hit flash uses `server_command::hit_flash`58 with `u32 handle, u8 intensity`; combat text uses `combat_number`99 with `u32 handle, u8 kind, f32 amount`. Kind0 is damage, kind1 is purple poison (`#ce76db`), kind2 is cyan, and kind3 is pink healing (`#ff94c9`). The current original WASM's f1969 color dispatch reads the stored kind at offset140 and selects these colors with `br_table`; the retained `new.wat.gz` matches a fresh WABT 1.0.42 decode of the frozen artifact. The earlier kind1 healing label was incorrect. Lightning arcs use75. Commands precede the corresponding snapshot when needed so a killing hit still has an existing target. Use actual mitigated damage or clamped healing; shield grants and overhealing do not create healing text.

Drop arrival uses header71. Pickup uses the collected flag and updates its transform toward the collector before delayed removal. Renderer fade uses `render_flags`28; layer27 is independent. The existing 300ms arrival collection delay and400ms retained presentation are local choices, not official server constants.

## Evidence and validation

Native wire tests check exact current bytes, non-symmetric x/y transform ordering, sparse field ordering, render/owner/mob-state semantics, health fractions and inventory boundaries. Browser validation uses the original WASM and normal socket, with read-only component/canvas checks. The current migration status is recorded in [client-update-2026-12-04.json](../../reports/client-update-2026-12-04.json).

The detailed prior-build disassembly, offsets, hexadecimal examples and original recording interpretations are preserved in [the archived baseline document](../../reference/2026-12-04/evidence/client-update/baseline-docs/docs/protocol/combat-projection.md). Its f1412/f2108 indices and version11 bytes belong exclusively to the 2026-11-30 build. Existing recording evidence keeps that identity and is decoded with the old schema.
