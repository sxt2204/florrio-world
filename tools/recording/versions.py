"""Frozen, independently selectable recording formats; never read live server keys.

The legacy specification comes from the pre-update server and Wasm goldens. The
2026-12-04 specification comes from the archived original Wasm extraction and
the new goldens. Only verified sparse fields and full schemas are listed here.
"""

from dataclasses import dataclass
from types import MappingProxyType

LEGACY_BUILD = 'b7216fcfdce20df7d438dec9bec4a7284e66f6f3'
CURRENT_BUILD = '367f7f58cf1d58cdab9c5375804f83d84adb471f'

GUEST_HELLO = 48
WORLD_SNAPSHOT = 1
CLIENT_RELIABLE = 1
SERVER_RELIABLE = 5
TAG_XOR_MASK = 1

LEGACY_FIELD_TYPES = MappingProxyType({
    1: 'varuint', 5: 'B', 14: 'B', 15: 'f', 19: 'varuint', 22: 'I',
    23: 'f', 24: 'f', 25: 'H', 26: 'descriptor', 27: 'B',
    28: 'B', 29: 'B', 30: 'B', 31: 'B', 32: 'B', 37: 'string', 38: 'string',
    52: 'descriptor', 53: 'B', 73: 'rgb', 81: 'pair', 82: 'B', 83: 'I',
    84: 'I', 85: 'I', 86: 'B', 89: 'B', 90: 'f', 91: 'I', 94: 'f', 95: 'f', 96: 'H',
})

# Names describe sparse field IDs, never full-component mask bit positions.
CURRENT_ENTITY_FIELDS = MappingProxyType({
    'slot_counter': (1, 'varuint'),
    'slot_flags': (2, 'B'),
    'slot_recharge': (3, 'varuint'),
    'slot_health': (4, 'B'),
    'slot_index': (5, 'B'),
    'radius': (8, 'f'),
    'petal_descriptor': (9, 'descriptor'),
    'petal_flags': (10, 'B'),
    'health': (11, 'B'),
    'shield': (12, 'B'),
    'health_flags': (13, 'B'),
    'gaze': (14, 'B'),
    'flower_flags': (15, 'varuint'),
    'equipment': (22, 'equipment'),
    'talents': (25, 'bytes14'),
    'render_layer': (27, 'B'),
    'render_flags': (28, 'B'),
    'position_x': (29, 'f'),
    'position_y': (31, 'f'),
    'angle': (32, 'H'),
    'projectile_flags': (33, 'B'),
    'projectile_type': (34, 'B'),
    'mob_state': (35, 'B'),
    'petal_owner': (43, 'I'),
    'attached_source': (44, 'I'),
    'effect_flags': (50, 'H'),
    'mob_descriptor': (57, 'descriptor'),
    'mob_flags': (58, 'B'),
    'web_flags': (59, 'B'),
    'view_zoom': (61, 'f'),
    'camera_x': (62, 'f'),
    'view_flags': (63, 'B'),
    'death_source': (65, 'death_source'),
    'view_follow': (67, 'I'),
    'camera_y': (68, 'f'),
    'map_resource': (70, 'pair'),
    'name': (80, 'string'),
    'name_metadata': (81, 'string'),
    'unix_seconds': (83, 'd'),
    'monotonic_milliseconds': (85, 'd'),
    'portal_color': (99, 'rgb'),
    'loot_descriptor': (100, 'loot_descriptor'),
    'loot_flags': (101, 'B'),
    'loot_count': (102, 'varuint'),
})
CURRENT_FIELD_TYPES = MappingProxyType(dict(CURRENT_ENTITY_FIELDS.values()))


@dataclass(frozen=True)
class BuildSpec:
    build_hash: str
    multiplier: int
    increment: int
    modulus: int
    initial_states: tuple
    permutation_seeds: tuple
    permutation_reserved: tuple
    reserved_opcodes: tuple
    round_moduli: tuple
    body_key_bytes: int
    reliable_key: bytes
    header_xor: int
    full_flag: int
    arriving_flag: int
    skip_components_flag: int
    component_bitmask_flag: int
    full_components: tuple
    full_geometry_mask: int
    field_types: object


LEGACY = BuildSpec(
    build_hash=LEGACY_BUILD,
    multiplier=100129, increment=854, modulus=2147483529,
    initial_states=(4281823865, 3959373176),
    permutation_seeds=(3314471798, 3636922487),
    permutation_reserved=((3, 66, 64, 65, 67, 48), (0, 4, 64)),
    reserved_opcodes=((3, 48, 64, 65, 66, 67), (0, 4, 64)),
    round_moduli=(18, 3), body_key_bytes=4,
    reliable_key=bytes.fromhex(
        'c80355dee3e1bbcd4daf3d95417dd619d61867f7c89d9b1710a280afa5856825d021'
        '7e55c74911d4c2a6e59b46340133b716d3dac987aefb01d6f714bc75580a57a21455'
        '756c4e5fdfbaaf078ed151bbacb5cb8d7b4f6066d11e11fe78cb0618c42078432e7c'
        '7d2f79300842deab4af5f90bfcff0f6135ad8247c4f385f719de2c2134d9c983066a'
        '2e5ddc3022a53c44034def93f4d20d1b1c1ce820d1b62664ba934c2cba25232fba4'
        '2dcb3bac2c227d75e19393fd511b73b32427887f1585abcd67d427230abfcef4814dc'
        '60641cfc21ab5914dc5b6bc8b96136356a9e31f38182c0d7a603b330fcfc86204f907'
        '6c35cbf88b2d6fd4f9b304ad86035b1f739'),
    header_xor=24, full_flag=1, arriving_flag=32, skip_components_flag=2,
    component_bitmask_flag=64, full_components=(2, 4), full_geometry_mask=0x000a,
    field_types=LEGACY_FIELD_TYPES,
)

CURRENT = BuildSpec(
    build_hash=CURRENT_BUILD,
    multiplier=128380, increment=1365, modulus=2147483456,
    initial_states=(3075803586, 2753352897),
    permutation_seeds=(2108451519, 2430902208),
    permutation_reserved=((3, 66, 64, 65, 67, 48), (0, 64, 4)),
    reserved_opcodes=((3, 48, 64, 65, 66, 67), (0, 4, 64)),
    round_moduli=(11, 1), body_key_bytes=5,
    reliable_key=bytes.fromhex(
        '30fc7d6bc40d1bafa83f52ca3f5b2d9d98447d1f9dbdf9ea9e2e640b6e786054'
        'd77c07fb1fc1762e44110c7ed05d5df48f53094e6719aa8ed02fa141e2cf237'
        'b74b4314dfcc990ef303fd54cd45c6afe3876b9baed46352085e2850528977fac'
        '97fd41eb2db00119e36fd1c4a3f3143805fcacaa11d339a0d4d9c5bea3d39f7'
        '1e9b0cbb543dba4d6387bbe15c00e17ec2bc6885a58fda5bb86d778fefcba96'
        'b6ef5b7807b918143b2bc641aff94d44545df4be18dcf21aff318e19879b257f4'
        'e9ced1baeb5079d1349640a696dc989103e73810360e5f027d6b372d4a24b2faf'
        '8f17be2177eca77b2d000c8a42f2aac873011ef1463da067cd6a089dc391a749'),
    header_xor=68, full_flag=1, arriving_flag=2, skip_components_flag=8,
    component_bitmask_flag=64, full_components=(2, 7), full_geometry_mask=0x42,
    field_types=CURRENT_FIELD_TYPES,
)

BUILDS = MappingProxyType({spec.build_hash: spec for spec in (LEGACY, CURRENT)})


def get_version(build=LEGACY_BUILD):
    if isinstance(build, BuildSpec):
        if BUILDS.get(build.build_hash) is build:
            return build
        raise ValueError(f'unregistered recording build {build.build_hash!r}')
    try:
        return BUILDS[build]
    except (KeyError, TypeError) as error:
        raise ValueError(f'unsupported recording build {build!r}; specify one of {", ".join(BUILDS)}') from error
