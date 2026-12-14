#!/usr/bin/env python3
"""Measure recorded transmission geometry without assuming births are AOI edges.

Frozen December 4 decoder. Retains only geometry, known input zoom and equipment
metadata; authentication, chat and other reliable bodies are never emitted.
"""

import argparse
from bisect import bisect_right
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.recording.audit.garden3_hornet import extract_checked
from tools.recording.audit.garden3_web import requests


def quantiles(values):
    values = sorted(values)
    return {str(p): values[int((len(values)-1)*p)] for p in (.5, .9, .99, 1)} if values else {}


def analyze(name, extracted, request_rows):
    frames = {(f['connection'], f['epoch'], f['sequence']): f for f in extracted['frames']}
    equipment, timeline = None, []
    for row in request_rows:
        p, command = row['payload'], row['command']
        if command == 53:
            equipment = p['descriptors'].copy()
        elif equipment is not None and command == 42:
            a, b = (slot['slot'] for slot in p['slots'])
            equipment[a], equipment[b] = equipment[b], equipment[a]
        elif equipment is not None and command == 32:
            equipment[p['slot']] = p['descriptor']
        elif equipment is not None and command == 27:
            equipment[p['slot']] = {'type': 0, 'rarity': None}
        else:
            continue
        ultra = equipment is not None and any(
            p['type'] == 17 and p['rarity'] == 6 for p in equipment[:10])
        timeline.append((row['relativeMs'], ultra))
    times = [t for t, _ in timeline]
    samples, wide = [], []
    excluded = Counter()
    for row in extracted['full']:
        if 'mob' not in row:
            continue
        if row['mob']['type'] in (12, 13):
            excluded['segmentFulls'] += 1
            continue
        frame = frames[row['connection'], row['epoch'], row['sequence']]
        camera = frame['camera']
        if not all(k in camera for k in ('x', 'y')):
            excluded['missingCamera'] += 1
            continue
        sample = {k: row[k] for k in ('connection', 'epoch', 'sequence', 'tick',
                                      'relativeMs', 'offset', 'endOffset', 'handle', 'radius')}
        sample.update(type=row['mob']['type'], x=row['x']-camera['x'], y=row['y']-camera['y'])
        samples.append(sample)
        index = bisect_right(times, row['relativeMs'])-1
        # Avoid initial unknown equipment, transitions, missing follow refs and
        # stale per-socket camera coordinates. These are exclusions, not zeros.
        if index < 0 or not timeline[index][1] or row['relativeMs']-times[index] < 1000:
            continue
        if not all(k in camera for k in ('px', 'py', 'follow')) or math.hypot(
                camera['x']-camera['px'], camera['y']-camera['py']) > 1:
            continue
        wide.append(sample)

    def summarize(rows):
        result = {'count': len(rows)}
        for axis in ('x', 'y'):
            result[axis+'NearSurface'] = quantiles(abs(s[axis])-s['radius'] for s in rows)
            if rows:
                result[axis+'MaximumWitness'] = max(rows, key=lambda s: abs(s[axis])-s['radius'])
        return result

    return dict(recording='data/local/recording/'+name,
        eventsSha256=hashlib.sha256((ROOT/'data/local/recording'/name/'events.ndjson').read_bytes()).hexdigest(),
        frames=len(frames), acceptedFullRecords=len(extracted['full']),
        extractionDiagnostics=extracted.get('extractionDiagnostics', {}), exclusions=dict(excluded),
        inputZoomCounts=dict(Counter(str(r['payload']['zoom']) for r in request_rows if r['command'] == 2)),
        allNonSegmentFulls=summarize(samples), stableUltraAntennaeMatchedCameraFulls=summarize(wide))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cache-dir', type=Path, help='Optional local extract_checked caches for repeated analysis')
    args = parser.parse_args()
    result = {'schema': 'world.recorded-visibility/1',
        'build': '367f7f58cf1d58cdab9c5375804f83d84adb471f',
        'method': 'Complete, non-overlapping full records paired with same-frame explicit camera coordinates; full transmission is not assumed to be an entity birth or an AOI entry.',
        'implementation': {'halfWidth': 1100, 'halfHeight': 630, 'fixedWorldPadding': 128,
                           'formula': 'halfExtent = calibratedBase * (1 + visionDelta) / clampedInputZoom + 128'},
        'limitations': [
            'Known-layout census only; unknown full layouts are never assigned guessed lengths.',
            'Segments 12/13 are excluded because visible tail dependencies retain leaders beyond the view.',
            'Full records include real births, baseline/resume retransmissions and visibility entries; maxima are not treated as exact AOI boundaries.',
            'Both recordings send input.zoom=1, so non-unit input zoom follows original native static instructions rather than a recording fit.',
            'Rare camera jumps and projection transitions exceed the fitted dense boundary; the calibration is an approximate sending allowance, not a recovered official server constant.'
        ], 'recordings': []}
    for name in ('Garden-2', 'Garden-3'):
        stem = name.lower().replace('-', '')
        cache = args.cache_dir/f'florr-visibility-{stem}.json' if args.cache_dir else None
        extracted = json.loads(cache.read_text()) if cache and cache.exists() else extract_checked(name)
        request_cache = args.cache_dir/f'florr-visibility-{stem}-requests.json' if args.cache_dir else None
        if request_cache and request_cache.exists():
            cached = json.loads(request_cache.read_text())
            rows = cached['equipment'] + [dict(command=2, payload={'zoom': float(z['zoom'])})
                for z in cached['zoom'] for _ in range(z['count'])]
            rows.sort(key=lambda row: row.get('relativeMs', float('inf')))
        else:
            rows = requests(ROOT/'data/local/recording'/name)
        result['recordings'].append(analyze(name, extracted, rows))
    args.output.write_text(json.dumps(result, indent=2)+'\n')


if __name__ == '__main__':
    main()
