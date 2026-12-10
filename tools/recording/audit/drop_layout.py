"""Bounded Nov30 ground-loot witnesses from Garden and Ant-Hell-2.

Run: python3 -m tools.recording.audit.drop_layout --output REPORT.json
Only confirmed loot full records and sparse records for their handles are read.
This is not a complete entity replay or an inferred inventory transaction log.
"""

import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.recording.analyze import read_events
from tools.recording.audit.support import nov30_frames
from tools.recording.entities import _following_header, read_value, sparse_record
from tools.recording.protocol import DecodeError, Reader
from tools.recording.versions import NOV30


def drop_full(data, offset):
    reader = Reader(data, offset, build=NOV30)
    handle = reader.number('I')
    flags = reader.number('B') ^ NOV30.header_xor
    if not handle or flags not in (65, 97) or reader.raw_u32() != 0x2004a:
        raise DecodeError('not the confirmed loot full layout')
    radius_flags, radius = reader.number('B'), reader.number('f')
    parent, y, x, angle = (reader.number(kind) for kind in ('I', 'f', 'f', 'H'))
    style = list(reader.take(2))
    descriptor = read_value(reader, 'loot_descriptor')
    collected, count = reader.number('B'), reader.varuint()
    if (not all(math.isfinite(value) for value in (x, y, radius)) or not 0 < radius < 1e6
            or style != [0, 10] or descriptor.get('variant') != 0
            or not 1 <= descriptor.get('type', 0) <= 118
            or not 0 <= descriptor.get('rarity', 10) < 10
            or collected not in (0, 1) or not 1 <= count <= 0xffffffff):
        raise DecodeError('invalid loot fields')
    _following_header(data, reader.offset, NOV30)
    return dict(h=handle, x=x, y=y, radius=radius, type=descriptor['type'],
                rarity=descriptor['rarity'], count=count, collected=collected,
                arriving=bool(flags & NOV30.arriving_flag), offset=offset,
                end=reader.offset, raw=data[offset:reader.offset].hex())


def extract(path):
    rows, known, stats = [], set(), Counter()
    for frame in nov30_frames(read_events(path)):
        if 'world' not in frame:
            continue
        stats['worldFrames'] += 1
        header = frame['world']
        data = frame['logical'][:header['entityEndOffset']]
        stamp = dict(seq=frame['sequence'], ms=frame.get('relativeMs'),
                     wallTimeMs=frame.get('wallTimeMs'), epoch=header['epoch'],
                     tick=header['tick'], connection=frame['connection'])
        offset = data.find(b'\x4a\x00\x02\x00', header['entityOffset'])
        while offset >= 5:
            try:
                row = drop_full(data, offset - 5)
                known.add(row['h'])
                rows.append(stamp | row)
                stats['full'] += 1
            except DecodeError:
                stats['rejectedFullCandidates'] += 1
            offset = data.find(b'\x4a\x00\x02\x00', offset + 4)
        for handle in known:
            needle = NOV30.encode_u32(handle).to_bytes(4, 'little')
            offset = data.find(needle, header['entityOffset'])
            while offset >= 0:
                try:
                    row = sparse_record(data, offset,
                        {59: 'loot_descriptor', 60: 'B', 61: 'varuint'}, NOV30)
                    if 'error' in row:
                        raise DecodeError(row['error'])
                    _following_header(data, row['endOffset'], NOV30)
                    fields = row['fields']
                    if set(fields) & {'23', '24', '59', '60', '61'}:
                        rows.append(stamp | dict(h=handle, fields=fields, offset=offset,
                            end=row['endOffset'], raw=data[offset:row['endOffset']].hex()))
                        stats['sparse'] += 1
                except DecodeError:
                    pass
                offset = data.find(needle, offset + 4)
    return rows, dict(stats)


def states(rows):
    by_tick = defaultdict(list)
    for row in rows:
        by_tick[row['epoch'], row['tick']].append(row)
    current, history, merges = {}, defaultdict(list), []
    for (epoch, tick), tick_rows in sorted(by_tick.items()):
        updates, witnesses = {}, {}
        for row in tick_rows:
            key = epoch, row['h']
            state = current.get(key, {}).copy()
            if 'type' in row:
                state.update({name: row[name] for name in
                              ('x', 'y', 'type', 'rarity', 'count', 'collected')})
            else:
                fields = row['fields']
                for name, field in (('x', '24'), ('y', '23'), ('count', '61'),
                                    ('collected', '60')):
                    if field in fields:
                        state[name] = fields[field]
            updates[key], witnesses[key] = state, row
        for key, state in updates.items():
            previous = current.get(key, {})
            if state.get('count', 0) <= previous.get('count', 0) or not previous:
                continue
            for source, endpoint in updates.items():
                prior = current.get(source, {})
                if (source == key or not endpoint.get('collected') or prior.get('collected')
                        or not all(name in prior for name in ('x', 'y'))
                        or (state.get('type'), state.get('rarity')) !=
                        (endpoint.get('type'), endpoint.get('rarity'))):
                    continue
                if math.hypot(endpoint['x'] - previous['x'],
                              endpoint['y'] - previous['y']) > 1:
                    continue
                merges.append(dict(epoch=epoch, tick=tick, target=key[1], source=source[1],
                    before=previous, after=state, donorBefore=prior, donorAfter=endpoint,
                    distanceBefore=math.hypot(prior['x'] - previous['x'],
                                              prior['y'] - previous['y']),
                    targetSeq=witnesses[key]['seq'], sourceSeq=witnesses[source]['seq']))
        current.update(updates)
        for key, state in updates.items():
            history[key].append(dict(tick=tick, **state))
    return history, merges


def layout_case(rows, history, tick, handles):
    births = [next(row for row in rows if row['h'] == handle and row['tick'] == tick
                   and 'type' in row) for handle in handles]
    endpoints = [next(row for row in history[birth['epoch'], birth['h']]
                      if row['tick'] == tick + 25) for birth in births]
    cx = sum(row['x'] for row in endpoints) / len(endpoints)
    cy = sum(row['y'] for row in endpoints) / len(endpoints)
    return dict(tick=tick, orderedTypes=[row['type'] for row in births],
                births=births, endpoints=endpoints, centroid=[cx, cy],
                radii=[math.hypot(row['x'] - cx, row['y'] - cy) for row in endpoints],
                pairDistances=[math.hypot(a['x'] - b['x'], a['y'] - b['y'])
                               for i, a in enumerate(endpoints) for b in endpoints[i + 1:]])


def audit(root):
    result = dict(schema='world.drop-layout-evidence/1', build=NOV30.build_hash, captures={})
    for name in ('Garden', 'Ant-Hell-2'):
        path = root / 'data/local/recording' / name
        rows, stats = extract(path)
        history, merges = states(rows)
        capture = dict(path=str(path.relative_to(root)),
                       eventsSha256=hashlib.sha256((path / 'events.ndjson').read_bytes()).hexdigest(),
                       stats=stats, uniqueHandles=len(history),
                       radiusCounts=dict(Counter(row['radius'] for row in rows if 'radius' in row)),
                       matchedMergePairs=len(merges))
        if name == 'Garden':
            capture['layout'] = [
                layout_case(rows, history, 51941198, [254171424, 526563494]),
                layout_case(rows, history, 51941532, [526877828, 523113365, 481938222])]
        else:
            capture['mergeWitnesses'] = [
                merge for merge in merges if merge['tick'] in (45678227, 45680987)]
            capture['countDeltaSample'] = next(row for row in rows
                if row['tick'] == 45678227 and row['h'] == 1033148495 and 'fields' in row)
        result['captures'][name] = capture
    result['observations'] = [
        'All checked full loot records use radius35 and native ground layer10.',
        'One batch shares its birth position. Two cards separate horizontally to150; '
        'three form a radius75 equilateral triangle, in successful drop-table order.',
        'A merge increments the retained handle count. The donor receives collected=1 '
        'and the retained card previous position. No new inventory claim is inferred.',
        'Matched merges include pre-update separations74.52,108.34 and139.81; '
        'nearby different types and rarities remain distinct.']
    result['limitations'] = [
        'Exact mask0x2004a and variant0 only; following boundaries are checked. '
        'Sparse reads require an already confirmed full handle. This is not a full replay.',
        'Server ticks merge observer sockets; repeated full/arrival records are not new drops.',
        'Radius75 and catalog order are supported by the selected two/three-card witnesses. '
        'Higher counts generalize the same polygon locally.',
        'Merge radius150, a0.5-second search interval and exponential easing9/s are local fits; '
        'the official server constants, survivor selection and expiry policy are not recovered.',
        'The common drift of a batch center in the capture is not modeled; '
        'the reconstruction anchors the polygon at the mob death position.',
        'Ownership isolation and frozen quantity after a pickup attempt protect local durable claims; '
        'these are not claims about unobserved official inventory transactions.']
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    text = json.dumps(audit(args.root), indent=2) + '\n'
    if args.output:
        args.output.write_text(text)
    else:
        print(text, end='')


if __name__ == '__main__':
    main()
