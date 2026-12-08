"""Frozen recording builds and compatibility exports for the offline readers."""

import json
from pathlib import Path
from types import MappingProxyType

if __package__:
    from .specification import BuildSpec, is_recording_spec, load_recording_spec, parse_build_spec
else:
    from specification import BuildSpec, is_recording_spec, load_recording_spec, parse_build_spec

ROOT = Path(__file__).resolve().parents[2]


def _load(path):
    raw = json.loads(path.read_text())
    if raw['schemaVersion'] != 1 or path.stem != raw['buildHash'][:8]:
        raise ValueError(f'invalid protocol specification {path}')
    return parse_build_spec(raw, path)


_specs = tuple(_load(path) for path in sorted((ROOT / 'protocol/builds').glob('*.json')))
BUILDS = MappingProxyType({spec.build_hash: spec for spec in _specs})
if len(BUILDS) != len(_specs):
    raise ValueError('duplicate protocol build hash')
# Historical names identify exact frozen builds, including when another build
# is observed on the same date.
NOV30, DEC04, DEC06 = (BUILDS[build] for build in (
    'b7216fcfdce20df7d438dec9bec4a7284e66f6f3',
    '367f7f58cf1d58cdab9c5375804f83d84adb471f',
    '8446a53529c8f53465a40f7f69c48cf565c97db0'))
BUILD_2026_11_30, BUILD_2026_12_04, BUILD_2026_12_06 = (spec.build_hash for spec in (NOV30, DEC04, DEC06))
LEGACY, LEGACY_BUILD = NOV30, NOV30.build_hash
CURRENT_BUILD = json.loads((ROOT / 'data/client.json').read_text())['build']
CURRENT = BUILDS[CURRENT_BUILD]

# Compatibility exports: views, never independent copies of version facts.
LEGACY_FIELD_TYPES = NOV30.field_types
NOV30_ENTITY_FIELDS = NOV30.entity_fields
DEC04_ENTITY_FIELDS, DEC04_FIELD_TYPES = DEC04.entity_fields, DEC04.field_types
DEC06_ENTITY_FIELDS, DEC06_FIELD_TYPES = DEC06.entity_fields, DEC06.field_types
CURRENT_ENTITY_FIELDS, CURRENT_FIELD_TYPES = CURRENT.entity_fields, CURRENT.field_types
NOV30_CLIENT_COMMANDS, NOV30_SERVER_COMMANDS = NOV30.client_commands, NOV30.server_commands
DEC04_CLIENT_COMMANDS, DEC04_SERVER_COMMANDS = DEC04.client_commands, DEC04.server_commands
DEC06_CLIENT_COMMANDS, DEC06_SERVER_COMMANDS = DEC06.client_commands, DEC06.server_commands
CLIENT_PAYLOADS, SERVER_PAYLOADS = CURRENT.client_payloads, CURRENT.server_payloads
GUEST_HELLO = CURRENT.transport['guest_hello']
WORLD_SNAPSHOT = CURRENT.transport['world_snapshot']
CLIENT_RELIABLE = CURRENT.transport['client_reliable']
SERVER_RELIABLE = CURRENT.transport['server_reliable']
TAG_XOR_MASK = CURRENT.tags['xor_mask']


def get_version(build=None):
    if isinstance(build, BuildSpec):
        if BUILDS.get(build.build_hash) is build or is_recording_spec(build):
            return build
        raise ValueError(f'unregistered recording build {build.build_hash!r}')
    try:
        return BUILDS[build]
    except (KeyError, TypeError) as error:
        raise ValueError(f'unsupported recording build {build!r}; specify one of {", ".join(BUILDS)}') from error
