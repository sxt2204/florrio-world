"""Bounded, build-specific entity evidence for the December Jungle recordings.

This reuses the checked full/sparse scanner. Physical connections and epochs
stay independent; no visibility arrival is treated as a birth or a death.
Only sanitized gameplay fields and explicitly safe commands leave the decoder.
"""

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.recording.analyze import decoded_frames, read_events
from tools.recording.audit.factory_wire import (
    PROVENANCE, SAFE_COMMANDS, observations, sanitized, sanitized_entity,
)
from tools.recording.specification import load_recording_spec


def export(recording, spec_path, prefix):
    spec = load_recording_spec(spec_path)
    catalog = json.loads((ROOT / 'data/catalog/catalog.json').read_text())
    registries = {name: {row['id'] for row in catalog[name + 's']}
                  for name in ('mob', 'petal')}
    known, diagnostics, mobs, petals, stops = {}, Counter(), Counter(), Counter(), Counter()
    entity_path = Path(str(prefix) + '-entities.ndjson')
    frame_path = Path(str(prefix) + '-frames.ndjson')
    with entity_path.open('w') as entities, frame_path.open('w') as frames:
        for frame in decoded_frames(read_events(recording), build=spec):
            diagnostics['frames'] += 1
            if frame.get('error') or frame.get('warning'):
                diagnostics['frameErrors'] += 1
            stamp = {name: frame[name] for name in PROVENANCE if name in frame}
            out = stamp | {name: frame[name] for name in (
                'direction', 'opcodeName', 'error', 'warning', 'recordedProtocolIdentifier',
                'recordedBuildHash') if name in frame}
            if 'world' in frame:
                world = frame['world']
                out['world'] = world
                key = frame['connection'], world['epoch']
                rows, errors, discarded = observations(
                    frame, spec, known.setdefault(key, set()), registries)
                diagnostics['worldFrames'] += 1
                diagnostics['entityRows'] += len(rows)
                diagnostics['discardedFullCandidates'] += discarded
                for error in errors:
                    stops[error['error']] += 1
                for row in rows:
                    observed = stamp | dict(group=frame['connection'], epoch=world['epoch'],
                                            tick=world['tick']) | sanitized_entity(row)
                    entities.write(json.dumps(observed, separators=(',', ':')) + '\n')
                    for name, counts in (('mob', mobs), ('petal', petals)):
                        value = row.get(name)
                        if value:
                            counts[f"{value['type']}:{value.get('rarity')}"] += 1
            for key in ('reliable', 'worldCommands'):
                if key in frame:
                    commands = frame[key]
                    out[key] = dict(complete=commands.get('complete', False),
                        epoch=commands.get('epoch'), records=[sanitized(row)
                            for row in commands.get('records', ())
                            if row.get('commandName') in SAFE_COMMANDS])
            frames.write(json.dumps(sanitized(out), separators=(',', ':')) + '\n')
    source = recording / 'events.ndjson'
    with source.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
    result = dict(schema='recording.jungle-dec12-wire/1', recording=str(recording),
        buildHash=spec.build_hash, eventsSha256=digest, diagnostics=dict(diagnostics),
        entityStops=dict(stops), fullMobDescriptors=dict(mobs), fullPetalDescriptors=dict(petals),
        limitations=['Bounded candidate decoding is not a complete world replay.',
                     'Every physical connection, epoch and full handle is independent.',
                     'First visibility/deletion alone does not establish birth/death.'])
    Path(str(prefix) + '-wire.json').write_text(json.dumps(result, indent=2) + '\n')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recording', type=Path)
    parser.add_argument('--spec', type=Path, required=True)
    parser.add_argument('--prefix', type=Path, required=True)
    args = parser.parse_args()
    result = export(args.recording, args.spec, args.prefix)
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
