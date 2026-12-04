# Frozen-client combat projection

This is the supported W2 subset of the original consumer, not a new client
schema. The server writes these records to the ordinary world socket; observers
only read the original Wasm memory and canvas. The immutable reference is build
`b7216fcfdce20df7d438dec9bec4a7284e66f6f3`, Wasm SHA-256
`5bd99d3ef8e20d6ca7fb61dcee4368373d8615cbf5526e541240ebe67e034633`.
The `wasm2wat` evidence used here has SHA-256
`054a6009322a9144f62c7bbd35edc00676ad674c1e7c9e3b782ee3fc3efb61b9`.
Existing REA evidence root:
`ev_2575faec532ced60518d894d17f8e7546397abf236535f844e0860ec3f81e080`.

## Records and consumers

Every helper in `server/wire/combat_projection.hpp` produces one sparse entity
record: `u32(handle), u8(24), varuint(1), fields..., varuint(1)`. The first `1`
ends the empty component list. Each field tag is `(field - previous_field) ^ 1`;
the last `1` ends fields. Values are not JSON and are not host-endian C++ structs.

| Field | Serialized value | Installed component and consumer |
| --- | --- | --- |
| 1 | `varuint(appearance_flags)` | f650 installs player component 1 at `entity+64`; f874 passes flags at `+12` to f633. Bits 0/1 drive attack/defend face geometry |
| 5 | `u8(gaze)` | component 1 `+20` is converted by f874 to `gaze * 2π/255`, independently of body rotation |
| 17 | `u8(slot_flags)` | component 3 `+16`; bit 1 (`2`) draws the original cross through f2077, reserved for Super+ mob special attacks. Ordinary suppression and redundant Unstackable copies keep this flag clear |
| 18,19,21 | `u8(health_fraction), varuint(recharge_progress), u8(slot)` | f838 installs the per-slot HUD record. f2074 draws the remaining-Health mask from field 18 (1–255). f903 supplies the rotating Recharge fill from field 19 (0–65535). A recharging slot sends full health to suppress the Health mask. Active slot indices are zero-based |
| 26 | `varuint(petal_type), u8(rarity)` | f1238 installs component 5 at `entity+76`; f479 reads the descriptor into `component+12` |
| 27 | `u8(0)` | component 5 byte `+14`; only the zero state is emitted |
| 28 | `u8(health_fraction)` | f1068 installs component 6 at `entity+80`; stores byte `+12` |
| 29 | `u8(0)` | component 6 byte `+13`; normalized shield amount; current world mechanics grant no shield |
| 30 | `u8(health_flags)` | component 6 byte `+14`; `2` selects the native mob health bar, while players retain the death/Continue behavior |
| 31,32 | `u8(0), u8(layer)` | component 7 at `entity+84`. Dead flowers use layer 6, drops 10, mobs 12, orbiting petals 15 and living flowers 16 |
| 37,38 | `cstring(name), cstring("")` | component 7 text, bounded to 96 server-side bytes |
| 52 | `varuint(mob_type), u8(rarity)` | f1234 installs component 14 at `entity+96`; f817 reads descriptor at `component+12` |
| 53 | `u8(flags & 3)` | component 14 byte `+14`; supported emitter defaults to zero |
| 59 | `varuint(0), varuint(petal_type), u8(rarity)` | f1067 installs component 17 at `entity+100`; f2093 variant 0 delegates to f479 |
| 60,61 | `u8(collected), varuint(count)` | component 17 `+15/+16`; starts the native collection shrink and preserves the stack count. Position fields 23/24 supply the flight |
| 85 | `u32(owner_handle)` | f613 links an orbiting petal to the followed flower. The renderer orders the followed player's petals above other flowers and below the followed flower |
| 86 | `u8(mob_state)` | component 24; bit 0 reflects an active target and bit 1 drives Queen Ant's native laying animation |
| 96 | `u16(effect_flags)` | component at `entity+108`; bit 3 (`8`) selects the original underground rendering path, including Worm body/trail animation |

Ordinary petal suppression (Shovel, shortcuts or disable-petal regions) and
redundant Unstackable copies send
field 19 as `0`, keeping the entire native Recharge mask dark. It does not set
field 17's cross. f903 reads the exact normalized fraction without automatically
advancing it; re-enabling starts a new authoritative recharge. The cross remains
reserved for Super+ mob special attacks.

f479 accepts types 1–118 and rarities 0–9; f817 accepts types 1–84 and rarities
0–9. Type zero has a special shorter representation and is deliberately excluded
from the supported appearance API. Drop variant 1 is also excluded.

The relevant **file offsets in the frozen Wasm**, obtained from `wasm-objdump
-d`, are:

| Reader | Offset and bytes | Meaning |
| --- | --- | --- |
| f1412 field 26 | `0x0ff90d: 10 d6 09`, `0x0ff919: 10 df 03`, `0x0ff923: 3b 00 0c` | call f1238, call f479, store packed descriptor at `+12` |
| f1412 field 28 | `0x0ff98a: 10 ac 08`, `0x0ff9e1: 3a 00 0c` | call f1068, store health byte at `+12` |
| f1412 field 29 | `0x0ff9e9: 10 ac 08`, `0x0ffa40: 3a 00 0d` | call f1068, store second byte at `+13` |
| f1412 field 52 | `0x1023d7: 10 d2 09`, `0x1023e3: 10 b1 06`, `0x1023ed: 3b 00 0c` | call f1234, call f817, store packed mob descriptor |
| f1412 field 59 | `0x103936: 10 ab 08`, `0x103c0e: 10 ad 10` | install component 17, dispatch descriptor variant through f2093 |

Function body starts: f479 `0x02bada`, f817 `0x0810fd`, f1247 `0x0ccfea`,
f1256 `0x0cef7f`, f1412 `0x0efcca`, f1430 `0x1107dc`, f1711 `0x1566e1`,
f1967 `0x1c3e6c`. These refer to the original artifact's function indices,
including imports, not wasm2c source line numbers.

## Appearance and health API

Create geometry with `full_transform_entity`, then use `entity_style_delta` for
nonplayer objects. The style helper installs component 7 without component 1,
which holds native flower drawing state. Players retain `basic_appearance_delta`.
Gambler (63), Titan (66), Mecha Flower (70), and Ghost (83) also require
component 1: their original mob draw methods f6127/f6131/f6140/f6285 pass
`entity+64` directly to f874. `mob_appearance_delta` installs it through sparse
field 1 before field 52, while retaining the original mob descriptor and health
flags. Without it, Mecha Flower reaches `f874:0x8aede` through
`f6140:0x4903d1` and `f1430:0x111c49`, matching the reported out-of-bounds trap.
These indices and offsets were checked against the frozen artifact and its
existing WAT evidence above with local `wasm-objdump -d`; they are not source
symbols. `W2-flower-mobs` exercises all four renderers, including entity
deletion/recreation, through the original browser and ordinary socket.
`player_face_delta` publishes authoritative action flags and gaze on creation
and whenever either changes, including stationary button presses and releases.
It also preserves equipped decorations in the same appearance field; equipment
changes publish a delta even when the flower is stationary.
The body transform remains upright. The current artifact/WAT identities were
reconfirmed with REA `ev_079e0550415aaecfc26fb60d055cddaa870efd2940b745f7597f8dc2987a2e3c`;
f1412's sparse fields 1/5 and f874 establish the separate gaze/action consumers.
Field 96 belongs to effect tints (component 26 at `entity+108`); it is not
emitted for ordinary attack/defend. Poison purple and dandelion pale effects
are separate from the action-driven face geometry.

`petal_appearance_delta` is also the supported projectile appearance: the
authoritative entity kind and motion distinguish orbiting petals from fired
projectiles, while their visible descriptor uses the original petal renderer.
f1430 checks component 5 and constructs its renderer from the factory table at
`4540608 + type * 40`. Its packed type/rarity is passed to the original factory.
For mobs, f1430 calls f487(type)'s factory and original drawing method.

Orbiting petals now publish their authoritative spring position. The world
simulation starts a recharged petal at the owner's center, applies the recovered
radial spring and damping each tick, and lets the rotating orbit target move
continuously. Newly created drops keep their actual position and use the
full-record arrival bit.

Wearable petals marked `isPassive` by the frozen catalog do not advance an orbit
phase, occupy orbit spacing, or publish separate petal sprites. Their abilities
remain simulated at the owner's center. The original flower renderer draws
visible attachments from field 1, not from the loadout descriptors alone:

| Petal | Appearance mask |
| --- | --- |
| Antennae | 4 |
| Cutter | 8 |
| Third Eye | 16 |
| Magic Eye | 128 |
| Disc | 256 |
| Corruption | 512 |
| Mecha Antennae | 16384 |
| Bandage | 32768 |
| Pharaoh Crown | 65536 |
| Goggles | 131072 |
| Champion Crown | 262144 |

REA static evidence `ev_af0b9c8e67cc689993f5ac10a679d947154a7ba224378e8381f16a9c753c6cda`
reconfirms the frozen artifact identity. f1412 writes field 1 to component 1
`+12`; f874 forwards it to f633, whose masks and native factory descriptors
identify these attachments. These are recovered Wasm function indices, not
original source names. `npm run test:wearables` exercises native Antennae,
Cutter, Third Eye and Disc, verifies that only Basic remains a separate sprite,
and checks attack, defend and unequip deltas through the real client.

Drops have their own pass: f1967 layer 10 reads component 17, builds a 20-byte
entry in the original queue rooted at `5415084/5415092`, and invokes the
descriptor's renderer. A drop does not need a counterfeit player or petal
component. Its normal full transform and component 7 are still required.

`health_delta(handle, health, max_health, flags)` writes
`round(255 * health/max_health)`, clamped to at least one for a living object.
Only authoritative health zero becomes byte zero. The shield field is zero for
new players and health updates; health changes do not grant a shield. f1247 converts component 6
bytes `+12/+13` to floats by dividing each by 255. The followed player's byte
`+12 == 0` is also f2078's original death UI condition. There is no recovered
absolute maximum-health field here: `max_health` is server authority used to
normalize health; byte `+13` is the independent shield fraction. Mob
projections use flags `2` so the original renderer draws its name, rarity and
health presentation together. When a mob dies, the same update sends health
zero and health flags zero before its retained sprite fades. A dead flower
also switches to layer 6, beneath mobs and drops.

Disabled equipment sends field 19 as zero and removes its active petal entity
without invoking break effects. Re-enabling starts a full
fresh recharge; time spent disabled never advances the recharge. This applies
to redundant Unstackable slots, shortcuts and Shovel's underground interval.
See `evidence/unstackable-disable.json` for the renderer and recording boundary.

Example complete sparse records (hex, handles 32772–32774):

```text
petal type 1 rarity 0: 04 80 00 00 18 01 1b 01 00 00 00 01
mob type 1 rarity 0:   05 80 00 00 18 01 35 01 00 00 00 01
drop type 1 rarity 0:  06 80 00 00 18 01 3a 00 01 00 01
health 25/100, 32769:  01 80 00 00 18 01 1d 40 00 00 00 02 01
```

Original names recovered from f427's table initialization and f487→f486's
definition setup, paired with strings in the Wasm data segments:

| Petal ID | Name | Mob ID | Name |
| --- | --- | --- | --- |
| 1 | basic | 1 | rock |
| 2 | light | 2 | cactus |
| 3 | rock | 3 | ladybug |
| 5 | rose | 4 | bee |
| 6 | stinger | 5 | ant_baby |
| 9 | missile | 6 | ant_worker |
| 14 | pollen | 7 | ant_soldier |

## Inventory projection

The existing version-11 `profile_command` serializer already emits all 1190
inventory varuints. f1711 consumes them into the array rooted at `5429328`.
f1256 and f1292 address `base + type * 40 + rarity * 4`, so the supported C++
index is **`type * 10 + rarity`**, implemented by `inventory_slot_index`.
Type zero is reserved; type 118 rarity 9 is the last slot, 1189. A successful
pickup must update this profile from the durable inventory after its
transaction commits, before publishing removal of the drop.

## Visible event boundary

The supported visible combat effects are original sprite motion, mob names,
rarity, native health bars, hit flash, numeric damage, petal fade on break and
reappearance with a new generation after recharge, original projectile
appearance, loot appearance, pickup flight, loot fade/removal, and an updated
inventory profile after pickup commits. The health projection also supplies the
original death condition; Continue is documented by the session implementation.

The drop's first full record carries header 57 (`25 | 32`), which f1412 consumes
as the entity arrival flag. This is distinct from the full-component bit and
does not change the component stream or body bytes. A browser regression on
2026-12-01 observed entity `+56 == 1` and a visible drop crop converging to its
settled frame after the arrival animation.

Command 86 carries `handle, normalized_flash_intensity`. Command 17 carries
`handle, kind, absolute_amount_f32`: kind 0 is damage, and kind 1 is healing
in the original pink RGB (206, 118, 219). The original client resolves the current
transform and merges repeated text of the same kind within 200 ms. The server
publishes those reliable commands before the corresponding snapshot so a killing hit still has an
existing target when its popup is created.

Rose/Dahlia bursts and Fang/lifesteal hits publish only the actual health restored
after healing reduction and the maximum-health clamp. Continuous healing,
Shell shield grants and overhealing converted to Amulet shield do not produce
healing numbers or hit flashes. The kind/color dispatch and 200 ms grouping
come from frozen f2108 in retained REA evidence
`ev_7cdca82da8d39cfa73a784310de902ab7bdbca57393426fcebce69cea0fe8ffd`
(`reference/2026-11-30/evidence/rea-evidence.json.gz`), whose artifact and decoded
WAT digests match the identities above. These are static consumer observations;
the server chooses which authoritative healing events to publish.
The 2026-12-04 local browser check exercised an actual Rose heal of 7.5 through
the normal socket and observed the original canvas drawing `8` with `#ce76db`.
The read-only canvas observation, event report and screenshot are retained in
`reports/local/healing-feedback/`.

Damage numbers are emitted only for flower and mob targets, using their actual
health loss after mitigation. Petals and petal projectiles retain command 86's
native hit flash without command 17's damage text, including the hit that breaks
the petal and starts its fade.

Component 7 byte `+12` is a timed fade/scale flag, not a relative time. The
server sets bit 0 on a disappearing nonplayer entity and keeps its last record
alive for 400 ms, exceeding the native 150 ms fade. Pickup uses component 17's
collected bit, updates its transform toward the collecting flower, and follows
the same delayed removal. Field 61 is a stack count, not a target handle: the
Ant-Hell-2 recording has counts 1–4 and continues sending coordinates alongside
field 60 after collection. The server retains the committed drop's presentation
and sends the collector's current position, using the original interpolation
and shrinking card renderer. Newly created drops wait 300 ms before proximity
collection so their native arrival is visible. These 300/400 ms server windows
are local presentation choices, not recovered official constants. See
`evidence/drop-pickup-flight.json` and the `W2-drop-flight` browser regression.

## Validation

The standalone C++ writer compile uses C++20 with `-Wall -Wextra -Werror`; exact
wire bytes above, tiny living health, zero health, and inventory boundary indices
are asserted. Browser verification must exercise the ordinary local WebSocket
and the frozen Wasm, assert the corresponding component pointers/descriptors
with read-only observation, and capture an original canvas with distinct
petal/mob/drop shapes. No reference asset or Wasm instruction is modified.
