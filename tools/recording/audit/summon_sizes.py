#!/usr/bin/env python3
"""Audit summon sizes from validated, sanitized summon_contacts caches."""

import argparse
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.recording.audit.summon_contacts import CACHE_SCHEMA, digest, ref, wild_link_kind

MULTIPLIERS = (1, 1.2, 1.5, 1.9, 3, 5, 8, 13)
PLAYER_TYPES = {7, 10, 18, 25}


def f32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


def multiplier(rarity, player=False, kind=None):
    if not 0 <= rarity < len(MULTIPLIERS):
        return None
    value = MULTIPLIERS[rarity]
    return f32(math.cbrt(value)) if player and kind in (7, 10, 25) else value


def size_inventory(frames):
    """Replay sparse size/descriptor/link changes; full records reset state."""
    states, scopes, known_mobs, groups = {}, {}, {}, {}
    snapshots = 0
    for frame in frames:
        snapshots += 1
        connection = frame['connection']
        scope = frame['shard'], frame['epoch']
        if scopes.get(connection) != scope:
            states[connection], scopes[connection] = {}, scope
        state = states[connection]
        for handle in frame['deleted']:
            state.pop(handle, None)
        for row in frame['rows']:
            value = state.setdefault(row['handle'], {})
            if row['full']:
                value.clear()
            value.update(row)
            observation = ref(frame, row)
            for key in ('radius', 'mob', 'mobFlags', 'petalOwner'):
                if key in row:
                    value[key + 'Observation'] = observation
            if value.get('mob'):
                known_mobs[scope + (row['handle'],)] = dict(
                    mob=value['mob'], observation=value['mobObservation'])
        for handle, value in state.items():
            mob, radius = value.get('mob'), value.get('radius')
            if not mob or radius is None or not math.isfinite(radius) or radius <= 0:
                continue
            kind, rarity = mob['type'], mob.get('rarity', -1)
            player = bool(value.get('mobFlags', mob.get('flags', 0)) & 1)
            source = known_mobs.get(scope + (value.get('petalOwner'),))
            categories = []
            if player:
                categories.append(('player', None))
            else:
                if kind in PLAYER_TYPES:
                    categories.append(('wild-control', None))
                if source:
                    link = wild_link_kind(kind, source['mob']['type'])
                    if link != 'unclassified-native-link':
                        categories.append((link, source['mob']['type']))
            for category, parent in categories:
                group = groups.setdefault((category, kind, rarity, parent), dict(
                    entities=defaultdict(set), radii={}, witnesses=[]))
                identity = scope + (handle,)
                if radius in group['entities'][identity]:
                    continue
                group['entities'][identity].add(radius)
                witness = dict(radius=radius, radiusObservation=value['radiusObservation'],
                    descriptorObservation=value['mobObservation'])
                if category not in ('player', 'wild-control'):
                    witness.update(sourceHandle=value['petalOwner'],
                        sourceObservation=source['observation'],
                        linkObservation=value['petalOwnerObservation'])
                if len(group['witnesses']) < 2:
                    group['witnesses'].append(witness)
                group['radii'].setdefault(radius, witness)
    result = []
    for (category, kind, rarity, parent), group in sorted(
            groups.items(), key=lambda item: (item[0][0], item[0][1], item[0][2], item[0][3] or 0)):
        radii = group['radii']
        witnesses = list(group['witnesses'])
        for radius in (min(radii), max(radii)):
            if radii[radius] not in witnesses:
                witnesses.append(radii[radius])
        summary = dict(category=category, type=kind, rarity=rarity, sourceType=parent,
            uniqueShardEpochHandles=len(group['entities']),
            entityRadiusMeasurements=sum(map(len, group['entities'].values())),
            entitiesWithRadiusChanges=sum(len(values) > 1 for values in group['entities'].values()),
            uniqueRadii=len(radii), radiusRange=[min(radii), max(radii)], witnesses=witnesses)
        if category == 'player':
            counts = Counter(radius for values in group['entities'].values() for radius in values)
            summary['radiusEntityCounts'] = sorted(map(list, counts.items()))
        result.append(summary)
    return dict(worldSnapshots=snapshots, sizes=result)


def fit_group(group, mobs):
    """Bounds test random sizes; fixed-size errors use wire f32 precision."""
    result = dict(group)
    result['sid'] = mobs[group['type']]['sid']
    if group['category'] in ('segment', 'carried-body'):
        result['fit'] = 'linked-body-inventory-only'
        return result
    simulation = mobs[group['type']]['simulation']
    common = [simulation.get('radiusMin', simulation['radius']),
              simulation.get('radiusMax', simulation['radius'])]
    player = group['category'] == 'player'
    scale = multiplier(group['rarity'], player, group['type'])
    result['commonRadiusRange'] = common
    if scale is None:
        result['fit'] = 'unobserved-rarity-model'
        return result
    low, high = group['radiusRange']
    predicted = [f32(value * scale) for value in common]
    # Wild fixed species occasionally differ by one f32 ULP because of
    # intermediate arithmetic. The player Ant/Beetle comparison is exact.
    tolerance = max(1e-5, max(predicted) * 2e-7)
    result.update(multiplier=scale, predictedRadiusRange=predicted,
        normalizedCommonRadiusRange=[low / scale, high / scale],
        withinPredictedBounds=low >= predicted[0] - tolerance and high <= predicted[1] + tolerance)
    if common[0] == common[1]:
        result['maxAbsoluteError'] = max(abs(value - predicted[0]) for value in (low, high))
        result['exactWireMatch'] = low == high == predicted[0]
    if player:
        old_scale = MULTIPLIERS[group['rarity']] * (
            .25 if group['type'] in (7, 10) else .48 if group['type'] == 25 else 1)
        old = [value * old_scale for value in common]
        result['previousPredictedRadiusRange'] = old
        result['previousOutOfBoundsMeasurements'] = sum(
            count for radius, count in group.get('radiusEntityCounts', [])
            if radius < old[0] - tolerance or radius > old[1] + tolerance)
        if common[0] == common[1]:
            result['previousMaxAbsoluteError'] = max(abs(value - old[0]) for value in (low, high))
    return result


def exponent_fit(groups):
    """Fit on Ant Rare/Epic only; reserve other tiers and Beetle for validation."""
    training, validation = {}, {}
    for group in groups:
        if group['category'] != 'player' or group['type'] not in (7, 10):
            continue
        rarity = group['rarity']
        if not 0 < rarity < len(MULTIPLIERS):
            continue
        low, high = group['radiusRange']
        if low != high:
            continue
        base = group['commonRadiusRange'][0]
        observation = dict(type=group['type'], rarity=rarity, radius=low, commonRadius=base,
                           impliedExponent=math.log(low / base) / math.log(MULTIPLIERS[rarity]))
        target = training if group['type'] == 7 and rarity in (2, 3) else validation
        target[group['type'], rarity, low] = observation
    rows = list(training.values())
    denominator = sum(math.log(MULTIPLIERS[row['rarity']]) ** 2 for row in rows)
    exponent = (sum(math.log(MULTIPLIERS[row['rarity']]) * math.log(row['radius'] / row['commonRadius'])
                    for row in rows) / denominator if denominator else None)
    return dict(training=list(training.values()), fittedExponent=exponent,
                validation=list(validation.values()),
                note='Each species/tier/size contributes once; recording/entity repeats are not independent fits.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recordings', nargs='*', type=Path)
    parser.add_argument('--cache-dir', type=Path, default=ROOT / 'build/analysis/summon-contacts')
    parser.add_argument('--output', type=Path,
                        default=ROOT / 'docs/recording/evidence/summon-sizes.json')
    args = parser.parse_args()
    catalog = json.loads((ROOT / 'data/catalog/catalog.json').read_text())
    mobs = {mob['id']: mob for mob in catalog['mobs']}
    recordings = args.recordings or sorted((ROOT / 'data/local/recording').iterdir())
    reports = []
    for recording in recordings:
        source_path = recording / 'events.ndjson'
        if not source_path.exists():
            continue
        cache = args.cache_dir / (recording.name + '.ndjson')
        if not cache.exists():
            raise ValueError(f'{cache} missing; run summon_contacts.py first')
        with cache.open() as source:
            header = json.loads(next(source))
            if header['schema'] != CACHE_SCHEMA or header['eventsSha256'] != digest(source_path):
                raise ValueError(f'{cache}: stale cache; regenerate with summon_contacts.py')
            report = size_inventory(map(json.loads, source))
        report['sizes'] = [fit_group(group, mobs) for group in report['sizes']]
        reports.append(dict(recording=recording.name, eventsSha256=header['eventsSha256'], **report))
        print(f"{recording.name}: {report['worldSnapshots']} snapshots, " +
              f"{sum(row['uniqueShardEpochHandles'] for row in report['sizes'] if row['category'] == 'player')} player entities",
              flush=True)
    groups = [group for report in reports for group in report['sizes']]
    result = dict(schema='recording.summon-sizes/1', recordingCount=len(reports),
        worldSnapshots=sum(report['worldSnapshots'] for report in reports),
        sourceCacheSchema=CACHE_SCHEMA, wildRarityMultipliers=MULTIPLIERS,
        playerFormula='commonRadius * float32(cbrt(wildRarityMultiplier)); Square retains wild multiplier',
        fit=exponent_fit(groups), recordings=reports, limitations=[
            'Only recovered bounded full/sparse entity records; decoding gaps are detailed in summon-contacts.json.',
            'Entity counts are scoped to recording/shard/epoch; repeats across recordings may be the same entity.',
            'Parent mobs must be independently identified; segments and carried bodies are separate categories.',
            'Wire radii, not screenshot pixels; species-specific renderer geometry is not inferred here.',
            'Cube-root is a recording-derived fit, not recovered original server code.',
            'Ant/Beetle: Rare/Epic/Mythic/Ultra; Sandstorm: Epic/Legendary/Mythic; Square: Common only.',
            'Random-radius bounds and uniform sampling remain a local approximation.',
            'Unobserved rarities, including Eternal/Unique local multipliers, are extrapolations.'])
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    main()
