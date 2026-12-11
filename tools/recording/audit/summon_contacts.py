#!/usr/bin/env python3
"""Inventory summons and bounded contact evidence across every saved recording.

Only sanitized entity records enter the optional cache. Authentication, names,
chat, frame payloads and socket URL paths are never retained.
"""

import argparse
import bisect
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import struct
import sys
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.recording.analyze import decoded_frames, read_events
from tools.recording.audit.desert_petal import extended_candidates
from tools.recording.audit.sewers_wire import boundary_rows, effect_label
from tools.recording.entities import _following_header, full_record, read_tags, read_value, scan_records, sparse_record
from tools.recording.protocol import DecodeError, Reader
from tools.recording.specification import load_recording_spec
from tools.recording.versions import DEC04, NOV30, get_version

KEEP_FIELDS = {
    'radius', 'position_x', 'position_y', 'angle', 'health', 'render_flags',
    'render_layer', 'mob_descriptor', 'mob_flags', 'petal_descriptor',
    'petal_flags', 'petal_owner', 'attached_source', 'monotonic_milliseconds',
    'view_follow', 'flower_flags', 'slot_petals', 'slot_health', 'slot_recharge',
    'slot_index', 'slot_flags', 'mob_state', 'effect_flags', 'equipment',
}
FULL_FIELDS = ('handle', 'offset', 'endOffset', 'componentMask', 'flags', 'boundary',
               'radius', 'x', 'y', 'angle', 'parent', 'mob', 'petal', 'healthBytes',
               'styleBytes', 'petalOwner', 'attachedSource', 'mobState', 'effectFlags',
               'opaqueSuffixHex')
ALIASES = {
    'position_x': 'x', 'position_y': 'y', 'render_flags': 'renderFlags',
    'render_layer': 'layer', 'petal_owner': 'petalOwner', 'attached_source': 'attachedSource',
    'mob_flags': 'mobFlags', 'mob_descriptor': 'mob', 'petal_descriptor': 'petal',
    'mob_state': 'mobState', 'effect_flags': 'effectFlags',
}
CACHE_SCHEMA = 'recording.summon-entities/3'


def current_extended_full(data, offset, spec):
    """52618cae f1568 effects14; bit cursor aligns before each scalar read."""
    reader = Reader(data, offset, build=spec)
    handle, header = reader.number('I'), reader.number('B')
    flags = header ^ spec.header_xor
    if not handle or not flags & spec.full_flag or not flags & spec.extended_header_flag:
        raise DecodeError('not an extended full record')
    if flags & ~(spec.full_flag | spec.arriving_flag | spec.extended_header_flag |
                 spec.component_bitmask_flag):
        raise DecodeError('unknown full flags')
    mask = (reader.raw_u32() & 0x3fffffff if flags & spec.component_bitmask_flag else
            sum(1 << (tag - 1) for tag in read_tags(reader, 30)))
    plan = [row for row in spec.full_component_readers if mask & (1 << (row['id'] - 1))]
    if sum(1 << (row['id'] - 1) for row in plan) != mask or not mask:
        raise DecodeError('unsupported extended components')
    values = {}
    pending, remaining = 0, 0

    def bit():
        nonlocal pending, remaining
        if not remaining:
            pending, remaining = reader.number('B'), 8
        value = pending & 1
        pending >>= 1
        remaining -= 1
        return value

    def scalar(kind):
        nonlocal remaining
        remaining = 0
        return read_value(reader, kind)

    for component in plan:
        for member in component['members']:
            values[member['name']] = ([scalar(member['type']) for _ in range(member['count'])]
                                      if 'count' in member else scalar(member['type']))
        if component['id'] == 14:
            if bit():
                scalar('B')
                scalar('varuint')
            scalar('f')
            for _ in range(16):
                if bit():
                    remaining = 0
                    effect_label(reader)
            scalar('f')
    if not (0 < values.get('radius', 0) < 1e6 and
            all(math.isfinite(values.get(key, math.nan)) for key in ('x', 'y'))):
        raise DecodeError('invalid extended geometry')
    for descriptor, maximum in (('mob_descriptor', 84), ('petal_descriptor', 118)):
        value = values.get(descriptor)
        if value and value['type'] and not (1 <= value['type'] <= maximum and value['rarity'] < 10):
            raise DecodeError('invalid extended descriptor')
    result = dict(handle=handle, offset=offset, endOffset=reader.offset, flags=flags,
                  componentMask=mask, namedFields=values, boundary='extended-with-following-header')
    result.update({key: values[key] for key in ('radius', 'x', 'y', 'parent', 'angle') if key in values})
    _following_header(data, reader.offset, spec)
    return result


def digest(path):
    result = hashlib.sha256()
    with path.open('rb') as source:
        for block in iter(lambda: source.read(1024 * 1024), b''):
            result.update(block)
    return result.hexdigest()


def anchored_records(frame, spec):
    """Recover after unsupported full layouts using independently checked anchors."""
    candidates = scan_records(frame['logical'], build=spec)[1]
    diagnostics = Counter()
    if spec is DEC04:
        candidates += list(extended_candidates(
            frame['logical'][:frame['world']['entityEndOffset']], diagnostics))
        full, sparse, stopped = boundary_rows(frame, candidates)
        return full + sparse, diagnostics + stopped
    data = frame['logical'][:frame['world']['entityEndOffset']]
    if spec.build_hash.startswith('52618cae') and spec.full_component_readers:
        for offset in range(frame['world']['entityOffset'], len(data) - 8):
            flags = data[offset + 4] ^ spec.header_xor
            if not flags & spec.full_flag or not flags & spec.extended_header_flag:
                continue
            try:
                candidates.append(current_extended_full(data, offset, spec))
            except (DecodeError, KeyError):
                pass
    full, spans = {}, []
    for row in sorted(candidates, key=lambda row: row['offset']):
        if row.get('componentMask') == spec.full_geometry_mask or 'endOffset' not in row:
            continue
        if spans and row['offset'] < spans[-1][1]:
            continue
        try:
            _following_header(data, row['endOffset'], spec)
        except DecodeError:
            continue
        full[row['offset']] = row
        spans.append((row['offset'], row['endOffset']))
    rows, visited = dict(full), set()
    for start in sorted({frame['world']['entityOffset']} |
                        {row['endOffset'] for row in full.values()}):
        offset = start
        while offset + 5 <= len(data) and offset not in visited:
            visited.add(offset)
            if offset in full:
                offset = full[offset]['endOffset']
                continue
            index = bisect.bisect_right(spans, (offset, len(data) + 1)) - 1
            if index >= 0 and offset < spans[index][1]:
                break
            if not struct.unpack_from('<I', data, offset)[0]:
                break
            try:
                reader = full_record if (data[offset + 4] ^ spec.header_xor) & spec.full_flag \
                    else sparse_record
                row = reader(data, offset, build=spec)
                if 'error' in row or 'endOffset' not in row:
                    raise DecodeError(row.get('error', 'unsupported full suffix'))
                end = row['endOffset']
                index = bisect.bisect_left(spans, (offset, 0))
                if index < len(spans) and spans[index][0] < end:
                    raise DecodeError('overlapping candidate')
                _following_header(data, end, spec)
            except DecodeError as error:
                diagnostics[str(error)] += 1
                break
            row['boundary'] = 'established-with-following-header'
            rows[offset] = row
            bisect.insort(spans, (offset, end))
            offset = end
    return list(rows.values()), diagnostics


def sanitize(row, spec):
    result = {key: row[key] for key in FULL_FIELDS if key in row}
    result['full'] = bool(row.get('flags', 0) & spec.full_flag)
    fields = dict(row.get('namedFields', {}))
    names = {number: name for name, (number, _) in spec.entity_fields.items()}
    fields.update({names[int(tag)]: value for tag, value in row.get('fields', {}).items()
                   if int(tag) in names})
    if spec is NOV30:
        # Frozen f2095/f1068/f1234 readers, same fields used by the existing
        # Nov30 recording audits. Unknown suffix links remain unassigned.
        historical = {28: 'health', 32: 'render_layer', 31: 'render_flags',
                      52: 'mob_descriptor', 53: 'mob_flags', 85: 'petal_owner'}
        fields.update({historical[int(tag)]: value for tag, value in row.get('fields', {}).items()
                       if int(tag) in historical})
    fields = {key: value for key, value in fields.items() if key in KEEP_FIELDS}
    if 'healthBytes' in result:
        result['health'] = result.pop('healthBytes')[0]
    if 'styleBytes' in result:
        first, second = result.pop('styleBytes')
        result['layer'], result['renderFlags'] = (second, first) if spec is NOV30 else (first, second)
    if spec is NOV30 and 'opaqueSuffixHex' in result:
        suffix = bytes.fromhex(result.pop('opaqueSuffixHex'))
        result['attachedSource'], result['petalOwner'] = struct.unpack_from('<II', suffix)
        result['effectFlags'] = struct.unpack_from('<H', suffix, len(suffix) - 2)[0]
    if 'health' in fields:
        result['health'] = fields['health']
    if 'render_layer' in fields:
        result['layer'] = fields['render_layer']
    if 'render_flags' in fields:
        result['renderFlags'] = fields['render_flags']
    for key, value in fields.items():
        if key in ALIASES or key == 'radius':
            result[ALIASES.get(key, key)] = value
    if 'mob' in result:
        result['mobFlags'] = result['mob'].get('flags', result.get('mobFlags', 0))
    result['fields'] = fields
    return result


def known_flower_prefix(frame, handle, spec):
    """Read a proven prefix for an independently identified flower, never a boundary."""
    if spec not in (NOV30, DEC04):
        return None
    data = frame['logical'][:frame['world']['entityEndOffset']]
    needle = struct.pack('<I', handle)
    offset = data.find(needle, frame['world']['entityOffset'])
    while offset >= 0:
        try:
            if spec is NOV30:
                row = full_record(data, offset, build=spec)
                if row.get('mob') or row.get('petal'):
                    raise DecodeError('not a flower prefix')
            else:
                reader = Reader(data, offset, build=spec)
                reader.number('I')
                flags = reader.number('B') ^ spec.header_xor
                allowed = (spec.full_flag | spec.arriving_flag | spec.extended_header_flag |
                           spec.component_bitmask_flag)
                if (not flags & spec.full_flag or not flags & spec.component_bitmask_flag or
                        flags & ~allowed):
                    raise DecodeError('not a full flower prefix')
                mask = reader.raw_u32() & 0x3fffffff
                if mask != 0x20147a:
                    raise DecodeError('unverified flower prefix')
                reader.number('B')
                radius = reader.number('f')
                health = list(reader.take(3))
                reader.number('B')
                flower_flags = reader.varuint()
                if not math.isfinite(radius) or not 0 < radius < 1e6:
                    raise DecodeError('invalid flower radius')
                row = dict(handle=handle, offset=offset, flags=flags, componentMask=mask,
                           radius=radius, healthBytes=health, prefixEndOffset=reader.offset,
                           namedFields={'flower_flags': flower_flags})
            result = sanitize(row, spec)
            result.pop('endOffset', None)
            result.update(full=False, prefixOnly=True, flower=True,
                          prefixEndOffset=row['prefixEndOffset'],
                          boundary='known-flower-prefix-only')
            return result
        except DecodeError:
            offset = data.find(needle, offset + 4)
    return None


def enrich_flowers(recording, cache):
    """Join bounded flower prefixes to existing sparse geometry without new anchors."""
    known = defaultdict(set)
    with cache.open() as source:
        next(source)
        for line in source:
            frame = json.loads(line)
            handles = known[frame['connection'], frame['epoch']]
            for row in frame['rows']:
                if row.get('mobFlags', 0) & 1 and row.get('petalOwner'):
                    handles.add(row['petalOwner'])
                if 'flower_flags' in row['fields']:
                    handles.add(row['handle'])
                if row['fields'].get('view_follow'):
                    handles.add(row['fields']['view_follow'])
    temporary = cache.with_suffix('.flowers.ndjson')
    count = 0
    try:
        with cache.open() as source, temporary.open('w') as output:
            output.write(next(source))
            worlds = (frame for frame in decoded_frames(read_events(recording)) if 'world' in frame)
            for line in source:
                saved, frame = json.loads(line), next(worlds)
                if saved['sequence'] != frame['sequence']:
                    raise ValueError('flower enrichment snapshot mismatch')
                spec = get_version(frame['buildHash'])
                for handle in known[saved['connection'], saved['epoch']]:
                    existing = [row for row in saved['rows'] if row['handle'] == handle]
                    for row in existing:
                        row['flower'] = True
                    if any('radius' in row for row in existing):
                        continue
                    prefix = known_flower_prefix(frame, handle, spec)
                    if prefix:
                        saved['rows'].append(prefix)
                        count += 1
                saved['rows'].sort(key=lambda row: row['offset'])
                output.write(json.dumps(saved, separators=(',', ':')) + '\n')
        temporary.replace(cache)
    finally:
        temporary.unlink(missing_ok=True)
    return count


def extract(recording, cache, specs):
    counts, diagnostics, connections = Counter(), Counter(), {}
    source = recording / 'events.ndjson'
    with cache.open('w') as output:
        output.write(json.dumps(dict(schema=CACHE_SCHEMA,
            recording=recording.name, eventsSha256=digest(source))) + '\n')
        for frame in decoded_frames(read_events(recording)):
            if frame.get('error'):
                diagnostics['outer:' + frame['error']] += 1
            if frame.get('warning'):
                diagnostics['capture:' + frame['warning']] += 1
            if 'world' not in frame:
                continue
            spec = specs.get(frame['buildHash']) or get_version(frame['buildHash'])
            counts['worldSnapshots'] += 1
            counts[spec.build_hash] += 1
            connection = frame['connection']
            shard = urlsplit(frame.get('url') or '').hostname or connection
            connections[connection] = shard
            rows, stopped = anchored_records(frame, spec)
            diagnostics.update(stopped)
            rows = [sanitize(row, spec) for row in sorted(rows, key=lambda row: row['offset'])]
            counts['records'] += len(rows)
            result = {key: frame[key] for key in ('sequence', 'connection', 'relativeMs', 'buildHash')}
            result.update(shard=shard, epoch=frame['world']['epoch'], tick=frame['world']['tick'],
                          deleted=frame['world']['deleted'], rows=rows)
            output.write(json.dumps(result, separators=(',', ':')) + '\n')
    return dict(counts=counts, diagnostics=diagnostics, connections=connections)


def ref(frame, row):
    return {key: frame[key] for key in
            ('sequence', 'connection', 'relativeMs', 'buildHash', 'shard', 'epoch', 'tick')} | {
            key: row[key] for key in
            ('handle', 'offset', 'endOffset', 'prefixEndOffset', 'boundary') if key in row}


def inventory(cache):
    groups = {}
    with cache.open() as source:
        header = json.loads(next(source))
        for line in source:
            frame = json.loads(line)
            for row in frame['rows']:
                mob = row.get('mob')
                if not row['full'] or not mob or 'radius' not in row:
                    continue
                flags = row.get('mobFlags', mob.get('flags', 0))
                key = mob['type'], mob.get('rarity', -1), flags
                group = groups.setdefault(key, dict(handles=set(), fullRecords=0,
                    radii=set(), owners=set(), samples=[]))
                group['fullRecords'] += 1
                identity = frame['shard'], frame['epoch'], row['handle']
                first = identity not in group['handles']
                group['handles'].add(identity)
                group['radii'].add(row['radius'])
                if row.get('petalOwner'):
                    group['owners'].add(row['petalOwner'])
                if first and len(group['samples']) < 3:
                    group['samples'].append(ref(frame, row) | {
                        key: row[key] for key in
                        ('radius', 'mob', 'mobFlags', 'petalOwner', 'attachedSource',
                         'health', 'renderFlags', 'x', 'y') if key in row})
    rows = []
    for (kind, rarity, flags), group in sorted(groups.items()):
        rows.append(dict(type=kind, rarity=rarity, mobFlags=flags,
            uniqueShardEpochHandles=len(group['handles']), fullRecords=group['fullRecords'],
            radiusRange=[min(group['radii']), max(group['radii'])],
            owners=sorted(group['owners']), samples=group['samples']))
    return header | dict(mobs=rows)


def wild_link_kind(child, parent):
    if (parent, child) in {(12, 13), (14, 15), (16, 17), (34, 35), (59, 60)}:
        return 'segment'
    if (parent, child) == (80, 81):
        return 'carried-body'
    if (parent, child) == (80, 42):
        return 'carrier-linked-offspring'
    if ((parent == 9 and child in (5, 6, 7, 8)) or
            (parent == 8 and child in (7, 40)) or (parent, child) in {
                (40, 7), (24, 23), (56, 56), (81, 42)} or
            (parent == 49 and child in (45, 46, 47, 48))):
        return 'offspring'
    return 'unclassified-native-link'


def contact_audit(cache, include_inventory=False):
    """Only fresh, live world-space endpoints count; overlap is not proof of damage."""
    states, epochs, ordinals, known_mobs = {}, {}, Counter(), {}
    wild_summons = {}
    groups, seen = {}, set()
    with cache.open() as source:
        next(source)
        for line in source:
            frame = json.loads(line)
            connection, tick = frame['connection'], frame['tick']
            ordinals[connection] += 1
            if epochs.get(connection) != frame['epoch']:
                states[connection], epochs[connection] = {}, frame['epoch']
            state = states[connection]
            for handle in frame['deleted']:
                state.pop(handle, None)
            refreshed = set()
            for row in frame['rows']:
                value = state.setdefault(row['handle'], {})
                if row['full']:
                    value.clear()
                value.update(row)
                value['observation'] = ref(frame, row)
                if 'radius' in row:
                    value['radiusObservation'] = value['observation']
                for key in ('x', 'y'):
                    if key in row:
                        value[key + 'Tick'] = tick
                if 'x' in row and 'y' in row:
                    refreshed.add(row['handle'])
                if 'flower_flags' in row['fields']:
                    value['flower'] = True
                if 'view_follow' in row['fields'] and row['fields']['view_follow']:
                    state.setdefault(row['fields']['view_follow'], {})['flower'] = True
                if value.get('mob'):
                    known_mobs[frame['shard'], frame['epoch'], row['handle']] = value['mob']
            for handle, value in state.items():
                if not value.get('mob') or value.get('mobFlags', 0) & 1:
                    continue
                parent = known_mobs.get((frame['shard'], frame['epoch'], value.get('petalOwner')))
                if not parent:
                    continue
                key = (value['mob']['type'], value['mob'].get('rarity', -1), parent['type'],
                       wild_link_kind(value['mob']['type'], parent['type']))
                group = wild_summons.setdefault(key, dict(handles=set(), samples=[]))
                identity = frame['shard'], frame['epoch'], handle
                if identity not in group['handles'] and len(group['samples']) < 2:
                    group['samples'].append(value['observation'] | dict(summoner=value['petalOwner']))
                group['handles'].add(identity)
            live = {handle: value for handle, value in state.items()
                    if all(key in value for key in ('x', 'y', 'radius'))
                    and value.get('parent', 0) in (0, 32779) and not value.get('attachedSource')
                    and value.get('health', 255) > 0 and not value.get('renderFlags', 0) & 1
                    and handle in refreshed}
            summons = [(handle, value) for handle, value in live.items()
                       if value.get('mob') and (value.get('mobFlags', 0) & 1 or
                           ((parent := known_mobs.get(
                               (frame['shard'], frame['epoch'], value.get('petalOwner')))) and
                            wild_link_kind(value['mob']['type'], parent['type']) in
                            ('offspring', 'carrier-linked-offspring')))]
            for handle, summon in summons:
                for other_handle, other in live.items():
                    if handle == other_handle:
                        continue
                    mob = other.get('mob')
                    player_summon = bool(summon.get('mobFlags', 0) & 1)
                    if not player_summon:
                        if other_handle == summon.get('petalOwner'):
                            relation = 'wild-child-parent'
                        elif mob and other.get('petalOwner') == summon.get('petalOwner'):
                            if (summon['mob']['type'], handle) > (mob['type'], other_handle):
                                continue
                            relation = 'wild-siblings'
                        elif mob:
                            relation = 'wild-child-other-mob'
                        elif other.get('flower'):
                            relation = 'wild-child-flower'
                        elif other.get('petal'):
                            relation = 'wild-child-petal'
                        else:
                            continue
                    elif mob and other.get('mobFlags', 0) & 1:
                        if (summon['mob']['type'], handle) > (mob['type'], other_handle):
                            continue
                        own, theirs = summon.get('petalOwner'), other.get('petalOwner')
                        relation = ('same-owner-summon' if own and own == theirs else
                                    'different-owner-summon' if own and theirs else 'unknown-owner-summon')
                    elif mob:
                        relation = 'wild-mob'
                    elif other.get('petal'):
                        relation = 'petal'
                    elif other.get('flower') or other_handle == summon.get('petalOwner'):
                        relation = 'owner-flower' if other_handle == summon.get('petalOwner') else 'other-flower'
                    else:
                        continue
                    distance = math.hypot(summon['x'] - other['x'], summon['y'] - other['y'])
                    ratio = distance / (summon['radius'] + other['radius'])
                    if ratio > 1.15:
                        continue
                    pair = (frame['shard'], frame['epoch'], tick, *sorted((handle, other_handle)))
                    observation = pair + (relation,)
                    if observation in seen:
                        continue
                    seen.add(observation)
                    key = relation, summon['mob']['type'], (mob or {}).get('type', -1)
                    group = groups.setdefault(key, dict(pairs=set(), samples=0, deepOverlapSamples=0,
                        surfaceSamples=0, minimumRatio=math.inf, witnesses=[], surfaceTicks=defaultdict(set)))
                    group['pairs'].add(pair[:2] + pair[3:])
                    group['samples'] += 1
                    group['deepOverlapSamples'] += ratio < .7
                    group['surfaceSamples'] += .97 <= ratio <= 1.03
                    if .97 <= ratio <= 1.03:
                        group['surfaceTicks'][pair[:2] + pair[3:] + (connection,)].add(ordinals[connection])
                    group['minimumRatio'] = min(group['minimumRatio'], ratio)
                    witness = ref(frame, summon) | dict(otherHandle=other_handle,
                        centerDistance=distance, radiusSum=summon['radius'] + other['radius'],
                        ratio=ratio, health=summon.get('health'), otherHealth=other.get('health'),
                        summonPosition=[summon['x'], summon['y']],
                        otherPosition=[other['x'], other['y']],
                        summonRadius=summon['radius'], otherRadius=other['radius'],
                        summonParent=summon.get('parent'), otherParent=other.get('parent'),
                        otherObservation=other['observation'],
                        summonRadiusObservation=summon['radiusObservation'],
                        otherRadiusObservation=other['radiusObservation'])
                    if len(group['witnesses']) < 3:
                        group['witnesses'].append(witness)
                    if ratio < .7 and not any(item['ratio'] < .7 for item in group['witnesses']):
                        group['witnesses'].append(witness)
    result = []
    for (relation, kind, other), group in sorted(groups.items()):
        longest = 0
        for ticks in group.pop('surfaceTicks').values():
            run, previous = 0, -2
            for tick in sorted(ticks):
                run = run + 1 if tick == previous + 1 else 1
                previous, longest = tick, max(longest, run)
        result.append(dict(relation=relation, summonType=kind, otherMobType=other,
                           uniquePairs=len(group.pop('pairs')), longestSurfaceRunSnapshots=longest, **group))
    if not include_inventory:
        return result
    return dict(contacts=result, wildLinkedEntities=[
        dict(type=kind, rarity=rarity, summonerType=parent, linkKind=link,
             uniqueShardEpochHandles=len(group['handles']), samples=group['samples'])
        for (kind, rarity, parent, link), group in sorted(wild_summons.items())])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recordings', nargs='*', type=Path)
    parser.add_argument('--cache-dir', type=Path, default=ROOT / 'build/analysis/summon-contacts')
    parser.add_argument('--reuse-cache', action='store_true')
    parser.add_argument('--enrich-flowers', action='store_true',
                        help='Recover known flower prefixes in existing caches as well')
    parser.add_argument('--spec', action='append', type=Path, default=[],
                        help='Wasm-recognized full component schema; repeat for each build')
    parser.add_argument('--output', type=Path,
                        default=ROOT / 'docs/recording/evidence/summon-contacts.json')
    args = parser.parse_args()
    specs = {spec.build_hash: spec for spec in map(load_recording_spec, args.spec)}
    args.cache_dir.mkdir(parents=True, exist_ok=True)
    recordings = args.recordings or sorted((ROOT / 'data/local/recording').iterdir())
    reports = []
    for recording in recordings:
        if not (recording / 'events.ndjson').exists():
            continue
        cache = args.cache_dir / (recording.name + '.ndjson')
        stats_file = args.cache_dir / (recording.name + '.stats.json')
        if args.reuse_cache and cache.exists() and stats_file.exists():
            stats = json.loads(stats_file.read_text())
            with cache.open() as source:
                header = json.loads(next(source))
                if header['schema'] != CACHE_SCHEMA:
                    raise ValueError('cache schema changed; regenerate without --reuse-cache')
                if header['eventsSha256'] != digest(recording / 'events.ndjson'):
                    raise ValueError('recording changed since cache extraction')
        else:
            stats = extract(recording, cache, specs)
        if args.enrich_flowers or not args.reuse_cache:
            if not stats.get('flowerPrefixEnrichment'):
                prefixes = enrich_flowers(recording, cache)
                stats['counts']['flowerPrefixes'] = prefixes
                stats['counts']['records'] += prefixes
                stats['flowerPrefixEnrichment'] = 1
            stats_file.write_text(json.dumps(stats, indent=2) + '\n')
        report = inventory(cache) | stats | contact_audit(cache, include_inventory=True)
        reports.append(report)
        print(f"{recording.name}: {stats['counts']['worldSnapshots']} snapshots; " +
              ', '.join(f"type{row['type']}/r{row['rarity']}:{row['uniqueShardEpochHandles']}"
                        for row in report['mobs'] if row['mobFlags'] & 1), flush=True)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(dict(schema='recording.summon-contacts/1',
        recordingCount=len(reports),
        worldSnapshots=sum(row['counts']['worldSnapshots'] for row in reports),
        nativeRuleSource='reference/52618cae/embedded/i18n/en_US/changelog.txt',
        recordings=reports,
        limitations=[
            'Known full layouts and anchored sparse records only; unparsed layouts are not absence.',
            'Mob flag1 identifies native player summons; parent links alone also occur on wild children.',
            'Handle counts are scoped to shard and epoch, not assumed globally unique.',
            'Outer decode errors and unsupported entity boundaries are retained per recording.',
            'Only both x/y refreshed in the same packet, live world-parent geometry enters contacts.',
            'Known Nov30/Dec04 flower prefixes supply geometry only and never establish record boundaries.',
            'When a flower parent is not recovered, its sparse coordinates are assumed world-space; witnesses retain null parents.',
            'Surface/deep-overlap counts alone do not establish collision or damage rules.',
            'Segment and carried-body links are inventoried separately and are not treated as summons.',
            'Wild child links require a source independently identified as a mob; world manager links are excluded.']), indent=2) + '\n')


if __name__ == '__main__':
    main()
