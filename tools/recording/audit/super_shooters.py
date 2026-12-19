"""Recheck retained Super Hornet/Wasp witnesses against their exact recording bytes.

This checks selected record boundaries/fields and native server clocks, not a
complete replay or unseen populations. Supply a Wasp spec regenerated from its
original b7216fcf Wasm: the archived schema lacks the monotonic clock field.
"""

import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path

from tools.recording.analyze import decoded_frames, read_events
from tools.recording.audit.summon_contacts import anchored_records
from tools.recording.entities import _following_header, full_record, scan_records, sparse_record
from tools.recording.specification import load_recording_spec
from tools.recording.versions import BUILDS

ROOT = Path(__file__).resolve().parents[3]
FIXTURES = ROOT / 'tests/recording/fixtures'


def witnesses(value):
    if isinstance(value, dict):
        if {'sequence', 'connection', 'tick', 'offset'} <= value.keys():
            yield value
        for child in value.values():
            yield from witnesses(child)
    elif isinstance(value, list):
        for child in value:
            yield from witnesses(child)


def names(row, spec):
    result = {name: row['fields'][str(index)] for name, (index, _) in spec.entity_fields.items()
              if str(index) in row.get('fields', {})}
    result.update(row.get('namedFields', {}))
    for source, target in [('x', 'x'), ('y', 'y'), ('angle', 'angle'), ('radius', 'radius'),
                           ('mobState', 'mob_state'), ('petalOwner', 'petal_owner'),
                           ('attachedSource', 'attached_source')]:
        if source in row:
            result[target] = row[source]
    if 'projectile' in row:
        result['projectile_type'] = row['projectile']['type']
    return result


def hornet_fields(row):
    result = {}
    for source, target in [('angleU16', 'angle'), ('radius', 'radius'), ('mobState', 'mob_state'),
                           ('attachedSource', 'attached_source'), ('petalOwner', 'petal_owner'),
                           ('projectileType', 'projectile_type')]:
        if source in row:
            result[target] = row[source]
    if 'position' in row:
        result.update(x=row['position'][0], y=row['position'][1])
    return result


def verify(fixture, recording_root, spec):
    path = recording_root / fixture['recording']
    with (path / 'events.ndjson').open('rb') as source:
        assert hashlib.file_digest(source, 'sha256').hexdigest() == fixture['eventsSha256']
    assert spec.build_hash == fixture['buildHash']
    selected = {(row['sequence'], row['offset']): row for row in witnesses(fixture)}
    wanted = defaultdict(list)
    for (sequence, _), row in selected.items():
        wanted[sequence].append(row)
    fields_checked = anchors_checked = records_checked = 0
    for frame in decoded_frames(read_events(path), build=spec):
        sequence = frame.get('sequence')
        if sequence not in wanted:
            continue
        assert 'world' in frame, (sequence, frame.get('error'))
        world = frame['world']
        data = frame['logical'][:world['entityEndOffset']]
        anchored, _ = anchored_records(frame, spec)
        anchors = {row['offset'] for row in anchored}
        clocks = [row for row in anchored if row['handle'] == 32776]
        if not any('monotonic_milliseconds' in names(row, spec) for row in clocks):
            clocks += scan_records(frame['logical'], handles=(32776,), build=spec)[1]
        clock_values = [names(row, spec)['monotonic_milliseconds'] for row in clocks
                        if 'error' not in row and 'monotonic_milliseconds' in names(row, spec)]
        for expected in wanted.pop(sequence):
            assert frame['connection'] == expected['connection']
            assert world['tick'] == expected['tick']
            if 'epoch' in expected:
                assert world['epoch'] == expected['epoch']
            offset = expected['offset']
            parser = full_record if (data[offset + 4] ^ spec.header_xor) & spec.full_flag \
                else sparse_record
            actual = parser(data, offset, build=spec)
            assert 'error' not in actual, (sequence, offset, actual.get('error'))
            assert actual['handle'] == expected.get('handle', fixture['sourceHandle'])
            _following_header(data, actual['endOffset'], spec)
            if 'endOffset' in expected:
                assert actual['endOffset'] == expected['endOffset']
            # Some Wasp witnesses recovered an exact known-handle sparse row
            # after an unsupported prefix. Reject overlap with every full anchor.
            assert not any(row['offset'] < offset < row['endOffset'] for row in anchored)
            anchors_checked += offset in anchors
            clock = expected.get('clock', expected.get('serverClockMs'))
            assert any(abs(value - clock) < 1e-5 for value in clock_values), (sequence, clock)
            observed = names(actual, spec)
            if 'fields' in expected:
                for key, value in expected['fields'].items():
                    assert observed.get(key) == value, (sequence, offset, key, observed.get(key), value)
                    fields_checked += 1
            else:
                # Source samples also contain carried state. Only fields
                # physically present in this selected record are byte witnesses.
                for key, value in hornet_fields(expected).items():
                    alias = 'position_' + key if key in ('x', 'y') else key
                    if key in observed or alias in observed:
                        assert observed.get(key, observed.get(alias)) == value, (sequence, offset, key)
                        fields_checked += 1
            records_checked += 1
        if not wanted:
            break
    assert not wanted, sorted(wanted)
    return dict(recording=fixture['recording'], buildHash=spec.build_hash,
                recordsChecked=records_checked, establishedAnchorRecords=anchors_checked,
                directlyObservedFieldsChecked=fields_checked,
                scope='Selected exact records and clocks; carried state and unseen population are not replayed.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--recordings-root', type=Path, default=ROOT / 'data/local/recording')
    parser.add_argument('--wasp-spec', type=Path, required=True)
    args = parser.parse_args()
    reports = []
    for kind in ('hornet', 'wasp'):
        fixture = json.loads((FIXTURES / f'super-{kind}-special.json').read_text())
        spec = load_recording_spec(args.wasp_spec) if kind == 'wasp' else BUILDS[fixture['buildHash']]
        reports.append(verify(fixture, args.recordings_root, spec))
        print(json.dumps(reports[-1], ensure_ascii=False), flush=True)


if __name__ == '__main__':
    main()
