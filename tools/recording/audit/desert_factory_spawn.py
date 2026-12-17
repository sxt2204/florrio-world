#!/usr/bin/env python3
"""Fit Desert/Factory ordinary encounter weights from recording first sightings.

One distinct (epoch, handle) first complete mob observation is one encounter.
Only positions inside regular pool polygons contribute to the fit. Summoned
entities and body segments are excluded from the species inventory. Factory is
read from the sanitized entity rows produced by factory_wire.py; Desert uses
the same checked merge used by desert_mob.py. No packet bodies or credentials
are written.
"""

import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import pickle
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from tools.recording.audit.desert_mob import CONNECTIONS, extract as extract_desert
from tools.recording.audit.scene import file_sha256
from tools.recording.versions import DEC04

DESERT = ROOT / 'data/local/recording/Desert'
FACTORY = ROOT / 'data/local/recording/Factory'
DESERT_MAP = ROOT / 'data/maps/world/desert.compiled.json'
FACTORY_MAP = ROOT / 'data/maps/world/factory.compiled.json'
FACTORY_GROUP = 'page:35854:factory'
# The recording has no player-owned ordinary mobs: every checked ordinary wild
# Desert full uses this unowned petalOwner value. Fire Ant Soldiers born from a
# burrow instead point at the parent Fire Ant Burrow handle.
UNOWNED_PETAL_OWNER = 32799
# Shiny Ladybug is kept in the ordinary Desert pool even though this sample
# contains no pure-pool first sight of it.
DESERT_PRESERVED_WEIGHTS = {'ladybug_shiny': 2}
DESERT_BODY_TYPES = frozenset((17,))
FACTORY_TYPES = {70: 'mecha_flower', 71: 'wasp_mecha', 72: 'spider_mecha',
                 74: 'crab_mecha', 75: 'assembler', 76: 'barrel'}


def contains(points, x, y):
    result = False
    for left, right in zip(points, points[1:] + points[:1]):
        if ((left[1] > y) != (right[1] > y) and
                x < (right[0] - left[0]) * (y - left[1]) / (right[1] - left[1]) + left[0]):
            result = not result
    return result


def first_records(fulls):
    """Earliest checked full per merged entity, with a deterministic duplicate tie break."""
    result = {}
    for row in fulls:
        key = row['epoch'], row['handle']
        rank = row['tick'], row['sequence']
        if key not in result or rank < (result[key]['tick'], result[key]['sequence']):
            result[key] = row
    return result


def witness(row):
    result = {name: row[name] for name in (
        'sequence', 'connection', 'epoch', 'tick', 'handle', 'x', 'y', 'radius')}
    result.update(type=row['mob']['type'], rarity=row['mob']['rarity'])
    if 'petalOwner' in row:
        result['petalOwner'] = row['petalOwner']
    else:
        result['petalOwner'] = row.get('namedFields', {}).get('petal_owner')
    return result


def map_sha(path):
    return file_sha256(path)


def desert_report(data, catalog):
    first = first_records(data['fulls'])
    areas = json.loads(DESERT_MAP.read_text())['spawnAreas']
    spawnable = [area for area in areas if area['density'] > 0]
    pure_areas = [area for area in spawnable if area['mobs'].strip() == 'desert']
    pure_ids = {area['id'] for area in pure_areas}
    # A point can lie in overlapping spawn polygons. It is a pool sample only
    # when every positive-density area containing it is an unmodified pool.
    counts, excluded, per_area, samples = Counter(), Counter(), defaultdict(Counter), {}
    all_inventory, owned_inventory, body_inventory = Counter(), Counter(), Counter()
    for row in first.values():
        sid = catalog.get(row['mob']['type'], f"map-object-{row['mob']['type']}")
        if row['mob']['type'] in DESERT_BODY_TYPES:
            body_inventory[sid] += 1
            continue
        all_inventory[sid] += 1
        if row['petalOwner'] != UNOWNED_PETAL_OWNER:
            owned_inventory[sid] += 1
            continue
        matched = [area for area in spawnable
                   if contains(area['points'], row['x'], row['y'])]
        if matched and all(area['id'] in pure_ids for area in matched):
            counts[sid] += 1
            per_area[matched[0]['id']][sid] += 1
            samples.setdefault(sid, witness(row))
        else:
            excluded['insideExplicitlyModifiedArea' if matched else 'outsideSpawnAreas'] += 1
    return dict(
        recording='data/local/recording/Desert', clientBuild=DEC04.build_hash,
        eventsSha256=file_sha256(DESERT / 'events.ndjson'), mapSha256=map_sha(DESERT_MAP),
        connections=sorted(CONNECTIONS), worldFrames=data['frames'],
        uniqueEpochHandles=len(first), parseDiagnostics=data['parseErrors'],
        allFirstSightInventory=dict(sorted(all_inventory.items())),
        ownedFirstSightInventory=dict(sorted(owned_inventory.items())),
        bodyFirstSightInventory=dict(sorted(body_inventory.items())),
        eligibleAreas=dict(
            rule='density > 0 and the mobs string is exactly "desert"; '
                 'all overlapping positive-density polygons must also be pure desert',
            total=len(pure_areas), visited=sorted(per_area)),
        poolFirstSightInventory=dict(sorted(counts.items())),
        poolFirstSightCount=sum(counts.values()),
        poolFirstSightByArea={area: dict(sorted(values.items()))
                              for area, values in sorted(per_area.items())},
        excludedWildFirstSights=dict(excluded),
        firstSightWitnesses=samples,
        total=sum(counts.values()),
    ), counts


def factory_report(data, catalog):
    meta = data['meta']
    areas = json.loads(FACTORY_MAP.read_text())['spawnAreas']
    # All eight ordinary Factory rooms reference the named factory pool.
    regular = [area for area in areas if area['mobs'] == 'factory']
    counts, outside, per_area, samples = Counter(), Counter(), defaultdict(Counter), {}
    all_inventory, assembler = Counter(), Counter()
    for key, row in meta.items():
        if key[0] != FACTORY_GROUP or row.get('epoch') != 1 or 'mob' not in row:
            continue
        mob_type = row['mob']['type']
        sid = FACTORY_TYPES.get(mob_type)
        if sid is None:
            continue
        all_inventory[sid] += 1
        if sid == 'assembler':
            assembler[sid] += 1
            continue
        matched = [area for area in regular
                   if contains(area['points'], row['x'], row['y'])]
        if matched:
            counts[sid] += 1
            per_area[matched[0]['id']][sid] += 1
            samples.setdefault(sid, witness(row))
        else:
            outside[sid] += 1
    return dict(
        recording='data/local/recording/Factory', clientBuild='cf6185d2dc13ee53eb001bc77cf608c2106c6e61',
        eventsSha256=file_sha256(FACTORY / 'events.ndjson'), mapSha256=map_sha(FACTORY_MAP),
        group=FACTORY_GROUP, clockTicks=len(data['clocks']),
        observationFullRows=data['fullRows'], entityCount=len(meta),
        allFirstSightInventory=dict(sorted(all_inventory.items())),
        poolFirstSightInventory=dict(sorted(counts.items())),
        poolFirstSightCount=sum(counts.values()),
        poolFirstSightByArea={area: dict(sorted(values.items()))
                              for area, values in sorted(per_area.items())},
        assemblerFirstSights=sum(assembler.values()),
        outsideRegularAreas=dict(sorted(outside.items())),
        eligibleAreas=dict(rule='Factory rooms whose mobs string is the named factory pool',
                           total=len(regular),
                           visited=sorted(per_area)),
        firstSightWitnesses=samples,
        total=sum(counts.values()),
    ), counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--desert-cache', type=Path,
                        help='pickle from desert_mob.py --track-cache (otherwise decode recording)')
    parser.add_argument('--factory-cache', type=Path,
                        help='pickle from factory_mob.py --cache (otherwise require --factory-entities)')
    parser.add_argument('--factory-entities', type=Path,
                        help='sanitized entity ndjson from factory_wire.py')
    parser.add_argument('--output', type=Path,
                        default=ROOT / 'docs/protocol/evidence/desert-factory-spawn-calibration.json')
    args = parser.parse_args()
    catalog = {row['id']: row['sid'] for row in
               json.loads((ROOT / 'data/catalog/catalog.json').read_text())['mobs']}

    if args.desert_cache:
        with args.desert_cache.open('rb') as stream:
            desert_data = pickle.load(stream)
    else:
        from tools.recording.analyze import read_events
        from tools.recording.audit.support import dec04_frames as decoded_frames
        desert_data = extract_desert(
            [frame for frame in decoded_frames(read_events(DESERT), build=DEC04)
             if 'world' in frame])

    if args.factory_cache:
        with args.factory_cache.open('rb') as stream:
            factory_data = pickle.load(stream)
    elif args.factory_entities:
        from tools.recording.audit.factory_mob import extract
        factory_data = extract(args.factory_entities)
    else:
        parser.error('Factory needs --factory-cache or --factory-entities (see factory-mobs.md)')

    desert, desert_counts = desert_report(desert_data, catalog)
    factory, factory_counts = factory_report(factory_data, catalog)
    applied_desert_counts = Counter(desert_counts)
    applied_desert_counts.update(DESERT_PRESERVED_WEIGHTS)
    report = dict(
        schema='world.recorded-desert-factory-spawn-calibration/1',
        method=[
            'Distinct (epoch, handle) first checked mob full observation; earliest tick, then earliest sequence.',
            'Desert merges all five physical sockets by epoch/tick/sequence; one sample per merged entity handle.',
            'Desert pool sample: wild mobs whose first position lies in positive-density polygons whose mobs string is exactly "desert", with all overlapping positive-density polygons also pure.',
            'Body segments and owned/summoned entities are not independent pool draws. Desert owned soldiers point at their Fire Ant Burrow through petalOwner.',
            'Factory pool sample: page:35854:factory, epoch 1, rooms that reference the factory pool; assembler and Garden/exterior first sightings are separate.',
            'Weights are the raw observed species counts, matching the Garden/Jungle calibration convention, except that the Desert pool retains ladybug_shiny at weight 2.',
        ],
        limitations=[
            'First sight is an encounter, affected by movement, combat, visibility and player routing; it is not an official spawn roll.',
            'Sample sizes differ per species; zero observations do not prove absence. Except for the retained ladybug_shiny weight, species absent from the pool sample receive no ordinary-pool weight in this fit.',
            'Desert explicitly weighted zones (cactus/sandstorm/beetle/burrow/ladybug_shiny extras) are excluded from the pool fit and retain their original weights.',
            'Factory exterior sightings are not ordinary room spawns; Garden entrance weights and Battle Royale copies are not changed.',
            'No authentication, raw packet payload, player names or damage values are retained in this report.',
        ],
        desertWeights=[dict(sid=sid, weight=weight) for sid, weight in
                       sorted(applied_desert_counts.items(), key=lambda item: (-item[1], item[0]))],
        desertWeightAdjustments=[dict(sid=sid, weight=weight,
                                      observedFirstSightCount=desert_counts.get(sid, 0))
                                 for sid, weight in sorted(DESERT_PRESERVED_WEIGHTS.items())],
        desertWeightTotal=sum(applied_desert_counts.values()),
        factoryWeights=[dict(sid=sid, weight=weight) for sid, weight in
                        sorted(factory_counts.items(), key=lambda item: (-item[1], item[0]))],
        factoryWeightTotal=factory['total'],
        recordings=dict(desert=desert, factory=factory),
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n')
    print(json.dumps(dict(desertWeightTotal=report['desertWeightTotal'],
                          factoryWeightTotal=report['factoryWeightTotal'],
                          desertWeights=report['desertWeights'],
                          factoryWeights=report['factoryWeights']), ensure_ascii=False))


if __name__ == '__main__':
    main()
