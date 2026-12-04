"""Bounded readers for known world fields and explicitly marked record candidates.

Full schemas are incomplete. Never skip an unknown field or guess the next record.
Scanning is a separate operation, and its results retain their candidate status.
"""

import math

if __package__:
    from .protocol import DecodeError, Reader
    from .versions import CURRENT_BUILD, LEGACY, LEGACY_BUILD, TAG_XOR_MASK, WORLD_SNAPSHOT, get_version
else:
    from protocol import DecodeError, Reader
    from versions import CURRENT_BUILD, LEGACY, LEGACY_BUILD, TAG_XOR_MASK, WORLD_SNAPSHOT, get_version

RARITIES = ('common', 'unusual', 'rare', 'epic', 'legendary', 'mythic', 'ultra',
            'super', 'eternal', 'unique')

# Sparse field IDs, not full-component mask bit positions. See projection-fields.json
# and combat_projection.hpp. No unknown payload is assumed to have zero length.
FIELD_TYPES = dict(LEGACY.field_types)


def read_tags(reader, maximum):
    result = []
    value = 0
    while True:
        delta = reader.varuint() ^ TAG_XOR_MASK
        if delta == 0:
            return result
        value += delta
        if value > maximum:
            raise DecodeError(f"tag {value} exceeds {maximum} at byte {reader.offset}")
        result.append(value)


def read_value(reader, kind):
    if kind == 'varuint':
        return reader.varuint()
    if kind == 'string':
        return reader.string()
    if kind == 'descriptor':
        value = reader.varuint()
        return {'type': value, 'rarity': reader.number('B')} if value else {'type': 0}
    if kind == 'pair':
        return [reader.varuint(), reader.varuint()]
    if kind == 'rgb':
        return list(reader.take(3))
    if kind == 'bytes14':
        return reader.take(14).hex()
    if kind == 'equipment':
        equipment = {}
        index = 0
        while True:
            delta = reader.varuint() ^ TAG_XOR_MASK
            if not delta:
                return equipment
            index += delta
            if not 1 <= index <= 20:
                raise DecodeError(f'equipment index {index} exceeds 1..20 at byte {reader.offset}')
            equipment[str(index)] = read_value(reader, 'descriptor')
    if kind == 'death_source':
        variant = reader.varuint()
        if variant == 0:
            return {'variant': variant, 'name': reader.string()}
        if variant == 1:
            return {'variant': variant, 'descriptor': read_value(reader, 'descriptor')}
        raise DecodeError(f'unknown death-source variant {variant} at byte {reader.offset}')
    if kind == 'loot_descriptor':
        variant = reader.varuint()
        if variant == 0:
            return {'variant': variant, **read_value(reader, 'descriptor')}
        if variant == 1:
            return {'variant': variant, 'value': reader.varuint()}
        raise DecodeError(f'unknown loot-descriptor variant {variant} at byte {reader.offset}')
    if kind not in ('B', 'H', 'I', 'f', 'd'):
        raise DecodeError(f"unsupported field type {kind!r}")
    value = reader.number(kind)
    if isinstance(value, float) and not math.isfinite(value):
        raise DecodeError(f"non-finite field at byte {reader.offset}")
    return value


def world_header(data):
    reader = Reader(data)
    if reader.number('B') != WORLD_SNAPSHOT:
        raise DecodeError('not a world snapshot')
    epoch, tick, ack = (reader.varuint() for _ in range(3))
    block_bytes = reader.varuint()
    # Recorded official packets use this length for a larger block, not simply
    # deletedCount * 4. Do not seek over it as a deletion-section length.
    deleted_count = reader.varuint()
    skip = reader.number('B')
    if deleted_count > (len(data) - reader.offset) // 4:
        raise DecodeError('deleted handle count exceeds frame')
    deleted = [reader.number('I') for _ in range(deleted_count)]
    entity_skip = reader.number('B')
    return {'epoch': epoch, 'tick': tick, 'ack': ack, 'blockBytes': block_bytes,
            'deleted': deleted, 'skipBytes': [skip, entity_skip],
            'entityOffset': reader.offset}


def sparse_record(data, offset, field_types=None, build=LEGACY_BUILD):
    spec = get_version(build)
    types = dict(spec.field_types) | (field_types or {})
    reader = Reader(data, offset)
    result = {'offset': offset, 'handle': reader.number('I'), 'fields': {},
              'boundary': 'scan-candidate'}
    flags = reader.number('B') ^ spec.header_xor
    if flags & spec.full_flag:
        raise DecodeError('not a sparse entity record')
    if spec.build_hash == CURRENT_BUILD and flags & ~(
            spec.arriving_flag | spec.skip_components_flag | spec.component_bitmask_flag):
        raise DecodeError('unknown sparse entity header flags')
    if not flags & spec.skip_components_flag:
        if flags & spec.component_bitmask_flag:
            result['componentMask'] = reader.number('I') & 0x3fffffff
        else:
            result['components'] = read_tags(reader, 30)
    field = 0
    try:
        while True:
            delta = reader.varuint() ^ TAG_XOR_MASK
            if not delta:
                break
            field += delta
            if field not in types:
                raise DecodeError(f"unknown sparse field {field} at byte {reader.offset}")
            result['fields'][str(field)] = read_value(reader, types[field])
    except DecodeError as error:
        result['error'] = str(error)
    result['endOffset'] = reader.offset
    return result


def full_record(data, offset, build=LEGACY_BUILD):
    """Read known geometry/mob prefixes; retain raw suffixes and exact offsets.

    The fixed installation mask and delta installation IDs are recorded separately.
    In f2095 the mob installer f1234 is mask bit 15; it is called component 14
    by the sparse field documentation. These numbering schemes must not be mixed.
    """
    spec = get_version(build)
    reader = Reader(data, offset)
    handle = reader.number('I')
    header = reader.number('B')
    flags = header ^ spec.header_xor
    if not flags & spec.full_flag or flags & spec.skip_components_flag or not handle:
        raise DecodeError('not an independently readable full record')
    current = spec.build_hash == CURRENT_BUILD
    if current and flags & ~(spec.full_flag | spec.arriving_flag | spec.component_bitmask_flag):
        raise DecodeError('unknown full entity header flags')
    if flags & spec.component_bitmask_flag:
        mask = reader.number('I') & 0x3fffffff
        if current and mask != spec.full_geometry_mask:
            raise DecodeError('unknown full component bitmask schema')
        # Only a known prefix with no unknown earlier component is readable.
        if not current and mask & 0xffff not in (0x000a, 0x006a, 0x00ea, 0x806a, 0x80ea, 0xc06a):
            raise DecodeError('unknown full component prefix')
    else:
        components = read_tags(reader, 30)
        if tuple(components) != spec.full_components:
            raise DecodeError('unknown full delta-component schema')
        mask = spec.full_geometry_mask
    radius_offset = reader.offset + 1
    radius_byte, radius = reader.number('B'), reader.number('f')
    if current:
        x, parent, y, angle = (reader.number(fmt) for fmt in ('f', 'I', 'f', 'H'))
    else:
        parent, y, x, angle = (reader.number(fmt) for fmt in ('I', 'f', 'f', 'H'))
    if not (0 < radius < 1e6 and all(math.isfinite(v) for v in (radius, x, y))):
        raise DecodeError('invalid geometry')
    result = {'offset': offset, 'handle': handle, 'header': header,
              'componentMask': mask, 'boundary': 'scan-candidate',
              'radiusOffset': radius_offset, 'radius': radius,
              'radiusHex': data[radius_offset:radius_offset + 4].hex(),
              'radiusByte': radius_byte, 'parent': parent, 'x': x, 'y': y, 'angle': angle}
    if current:
        result.update(prefixEndOffset=reader.offset, endOffset=reader.offset)
        return result
    if mask & 0x20:
        # f1068's full reader consumes three bytes (unlike sparse fields 28/29).
        result['healthBytes'] = list(reader.take(3))
    if mask & 0x40:
        result['styleBytes'] = list(reader.take(2))
    if mask & 0x80:
        # f2085 installs a marker only; it has no serialized full payload.
        result['component8Present'] = True
    if mask & 0x4000:
        result['linkedEntity'] = reader.number('I')
    if mask & 0x8000:
        result['mob'] = read_value(reader, 'descriptor')
        result['mob']['flags'] = reader.number('B')
        if not (1 <= result['mob']['type'] <= 84 and result['mob']['rarity'] < 10):
            raise DecodeError('invalid mob descriptor')
    result['prefixEndOffset'] = reader.offset
    # Recorded mob full layouts. Retain the tail opaquely; its length is checked
    # against the following record rather than assigning unconfirmed semantics.
    suffix_bytes = {0x024080ea: 10, 0x0240806a: 10,
                    0x02c0806a: 11, 0x02c0c06a: 11}.get(mask)
    if suffix_bytes is not None:
        result['opaqueSuffixHex'] = reader.take(suffix_bytes).hex()
        result['endOffset'] = reader.offset
        following = Reader(data, reader.offset)
        next_handle = following.number('I')
        if next_handle and following.number('B') not in (10, 24, 25, 26, 57, 58, 89, 121):
            raise DecodeError('known mob layout has no following record boundary')
        result['followingBoundaryChecked'] = True
    elif mask == 0x000a:
        result['endOffset'] = reader.offset
    return result


def scan_records(data, handles=(), field_types=None, build=LEGACY_BUILD):
    """Search only the snapshot entity area; never scan compressed or auth bytes."""
    spec = get_version(build)
    header = world_header(data)
    wanted = set(handles)
    records = []
    start = header['entityOffset']
    if spec.build_hash == CURRENT_BUILD:
        full_headers = {spec.header_xor ^ (spec.full_flag | arriving | bitmask)
                        for arriving in (0, spec.arriving_flag)
                        for bitmask in (0, spec.component_bitmask_flag)}
        sparse_headers = {spec.header_xor ^ (arriving | skip | bitmask)
                          for arriving in (0, spec.arriving_flag)
                          for skip in (0, spec.skip_components_flag)
                          for bitmask in (0, spec.component_bitmask_flag)}
    else:
        full_headers = (25, 57, 89, 121)
        sparse_headers = (10, 24, 26, 58)
    for offset in range(start, len(data) - 8):
        wire_header = data[offset + 4]
        if wire_header not in full_headers:
            continue
        try:
            record = full_record(data, offset, spec)
            if not wanted or record['handle'] in wanted:
                records.append(record)
        except DecodeError:
            pass
    # Sparse search requires an explicit full handle; do not scan for arbitrary
    # headers in floats/strings and present the resulting coincidences as records.
    for handle in wanted:
        needle = handle.to_bytes(4, 'little')
        offset = data.find(needle, start)
        while offset >= 0:
            if offset + 5 < len(data) and data[offset + 4] in sparse_headers:
                try:
                    records.append(sparse_record(data, offset, field_types, spec))
                except DecodeError:
                    pass
            offset = data.find(needle, offset + 4)
    return header, sorted(records, key=lambda record: record['offset'])
