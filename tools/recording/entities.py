"""Bounded readers for known world fields and explicitly marked record candidates.

Full schemas are incomplete. Never skip an unknown field or guess the next record.
Scanning is a separate operation, and its results retain their candidate status.
"""

import math

if __package__:
    from .protocol import DecodeError, Reader
else:
    from protocol import DecodeError, Reader

RARITIES = ('common', 'unusual', 'rare', 'epic', 'legendary', 'mythic', 'ultra',
            'super', 'eternal', 'unique')

# Sparse field IDs, not full-component mask bit positions. See projection-fields.json
# and combat_projection.hpp. No unknown payload is assumed to have zero length.
FIELD_TYPES = {
    1: 'varuint', 5: 'B', 14: 'B', 15: 'f', 19: 'varuint', 22: 'I',
    23: 'f', 24: 'f', 25: 'H', 26: 'descriptor', 27: 'B',
    28: 'B', 29: 'B', 30: 'B', 31: 'B', 32: 'B', 37: 'string', 38: 'string',
    52: 'descriptor', 53: 'B', 73: 'rgb', 81: 'pair', 82: 'B', 83: 'I',
    84: 'I', 85: 'I', 86: 'B', 89: 'B', 90: 'f', 91: 'I', 94: 'f', 95: 'f', 96: 'H',
}


def read_tags(reader, maximum):
    result = []
    value = 0
    while True:
        delta = reader.varuint() ^ 1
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
    if kind not in ('B', 'H', 'I', 'f', 'd'):
        raise DecodeError(f"unsupported field type {kind!r}")
    value = reader.number(kind)
    if isinstance(value, float) and not math.isfinite(value):
        raise DecodeError(f"non-finite field at byte {reader.offset}")
    return value


def world_header(data):
    reader = Reader(data)
    if reader.number('B') != 1:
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


def sparse_record(data, offset, field_types=None):
    types = FIELD_TYPES | (field_types or {})
    reader = Reader(data, offset)
    result = {'offset': offset, 'handle': reader.number('I'), 'fields': {},
              'boundary': 'scan-candidate'}
    flags = reader.number('B') ^ 24
    if flags & 1:
        raise DecodeError('not a sparse entity record')
    if not flags & 2:
        if flags & 64:
            result['componentMask'] = reader.number('I') & 0x3fffffff
        else:
            result['components'] = read_tags(reader, 30)
    field = 0
    try:
        while True:
            delta = reader.varuint() ^ 1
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


def full_record(data, offset):
    """Read known geometry/mob prefixes; retain raw suffixes and exact offsets.

    The fixed installation mask and delta installation IDs are recorded separately.
    In f2095 the mob installer f1234 is mask bit 15; it is called component 14
    by the sparse field documentation. These numbering schemes must not be mixed.
    """
    reader = Reader(data, offset)
    handle = reader.number('I')
    header = reader.number('B')
    flags = header ^ 24
    if not flags & 1 or flags & 2 or not handle:
        raise DecodeError('not an independently readable full record')
    if flags & 64:
        mask = reader.number('I') & 0x3fffffff
        # Only a known prefix with no unknown earlier component is readable.
        if mask & 0xffff not in (0x000a, 0x006a, 0x00ea, 0x806a, 0x80ea, 0xc06a):
            raise DecodeError('unknown full component prefix')
    else:
        components = read_tags(reader, 30)
        if components != [2, 4]:
            raise DecodeError('unknown full delta-component schema')
        mask = 0x000a
    radius_offset = reader.offset + 1
    radius_byte, radius = reader.number('B'), reader.number('f')
    parent, y, x, angle = (reader.number(fmt) for fmt in ('I', 'f', 'f', 'H'))
    if not (0 < radius < 1e6 and all(math.isfinite(v) for v in (radius, x, y))):
        raise DecodeError('invalid geometry')
    result = {'offset': offset, 'handle': handle, 'header': header,
              'componentMask': mask, 'boundary': 'scan-candidate',
              'radiusOffset': radius_offset, 'radius': radius,
              'radiusHex': data[radius_offset:radius_offset + 4].hex(),
              'radiusByte': radius_byte, 'parent': parent, 'x': x, 'y': y, 'angle': angle}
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


def scan_records(data, handles=(), field_types=None):
    """Search only the snapshot entity area; never scan compressed or auth bytes."""
    header = world_header(data)
    wanted = set(handles)
    records = []
    start = header['entityOffset']
    for offset in range(start, len(data) - 8):
        wire_header = data[offset + 4]
        if wire_header not in (25, 57, 89, 121):
            continue
        try:
            record = full_record(data, offset)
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
            if offset + 5 < len(data) and data[offset + 4] in (10, 24, 26, 58):
                try:
                    records.append(sparse_record(data, offset, field_types))
                except DecodeError:
                    pass
            offset = data.find(needle, offset + 4)
    return header, sorted(records, key=lambda record: record['offset'])
