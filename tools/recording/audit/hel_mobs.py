"""Audit Hel geometry, movement and native attacks from bounded entity observations.

python3 -m tools.recording.audit.hel_mobs --export --prefix /tmp/hel
The existing recording decoder performs framing; this module only extends the
functional full-entity schema and measures sanitized world entities.
"""
from __future__ import annotations

import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import sys
import tempfile

if __package__ in (None, ''):
    sys.path.insert(0, str(Path(__file__).resolve().parents[3]))

from tools.recording.audit import factory_mob as tracks
from tools.recording.audit.factory_wire import export


ROOT = Path(__file__).resolve().parents[3]
BUILD = '52618caec8c835bda88ce34c17aa6214ef3f7f84'
READERS = ROOT / 'docs/protocol/evidence/hel-full-component-readers.json'
HEL = {55: 'beetle_hel', 58: 'spider_hel', 59: 'centipede_hel',
       60: 'centipede_hel_body', 61: 'wasp_hel', 63: 'gambler'}
PETALS = (46, 67, 75, 76, 102)
SCALES = (1, 1.2, 1.5, 1.9, 3, 5, 8)


def export_recording(recording, prefix):
    raw = json.loads((ROOT / 'protocol/builds/52618cae.json').read_text())
    assert raw['buildHash'] == BUILD
    raw['fullComponentReaders'] = json.loads(READERS.read_text())['fullComponentReaders']
    raw['transport'].setdefault('server_compressed', 2)
    # The temporary spec reuses the frozen decoder verbatim. Only public entity
    # member layouts are persisted alongside this audit.
    with tempfile.TemporaryDirectory(prefix='hel-entity-spec-') as directory:
        spec = Path(directory) / 'spec.json'
        spec.write_text(json.dumps(raw))
        return export(recording, spec, prefix)


def observed(data):
    rows = {key: list(tracks.samples(value)) for key, value in data['tracks'].items()}
    ticks = {key: [row[tracks.TICK] for row in value] for key, value in rows.items()}

    def at(key, tick):
        index = bisect_right(ticks.get(key, ()), tick) - 1
        return rows[key][index] if index >= 0 else None

    def time(key, tick):
        return data['clocks'].get(key[:2] + (int(tick),))

    def elapsed(key, start, end):
        a, b = time(key, start), time(key, end)
        return b - a if a is not None and b is not None else None

    return rows, at, time, elapsed


def motion(data):
    stable, examples = defaultdict(list), defaultdict(list)
    for key, rows in tracks.velocities(data).items():
        mob = data['meta'][key]['mob']
        if mob['type'] not in HEL:
            continue
        for index, row in enumerate(rows):
            window = rows[max(0, index - 7):index + 1]
            if (len(window) == 8 and window[-1]['tick'] == window[0]['tick'] + 7
                    and len({(r['state'], r['health'], r['fullTick']) for r in window}) == 1
                    and min(r['speed'] for r in window) > 5
                    and max(r['speed'] for r in window) / min(r['speed'] for r in window) < 1.02
                    and row['tick'] - row['fullTick'] <= 300):
                group = mob['type'], mob['rarity'], row['state']
                stable[group].append(row['speed'])
                if len(examples[group]) < 2:
                    examples[group].append(dict(handle=key[2], epoch=key[1], **row))
    return [dict(type=kind, rarity=rarity, state=state,
                 **tracks.distribution(values), examples=examples[kind, rarity, state])
            for (kind, rarity, state), values in sorted(stable.items())]


def beetle_turns(data):
    values = []
    for key, rows in tracks.velocities(data).items():
        if data['meta'][key]['mob']['type'] != 55:
            continue
        values.extend(abs(row['omega']) for row in rows
                      if row['state'] == 1 and row['health'] == 255
                      and row['tick'] - row['fullTick'] < 300 and abs(row['omega']) > .05)
    return dict(absoluteRadiansPerSecond=tracks.distribution(values),
                limitation='Healthy chasing adjacent explicit ticks; turns below0.05rad/s omitted. '
                           'The repeated upper plateau supports a1.4rad/s reconstruction cap.')


def healthy_idle_motion(data):
    values = defaultdict(list)
    for key, rows in tracks.velocities(data).items():
        kind = data['meta'][key]['mob']['type']
        if kind not in HEL:
            continue
        values[kind].extend(row['speed'] for row in rows
                            if row['state'] == 0 and row['health'] == 255
                            and row['tick'] - row['fullTick'] <= 300)
    return dict(
        cohorts=[dict(type=kind, **tracks.distribution(speeds))
                 for kind, speeds in sorted(values.items())],
        limitation='Healthy state0 adjacent explicit ticks, including acceleration and pauses. '
                   'State0 can include chase-transition tails. A stable-window-only selection '
                   'overrepresents those tails; neither its median nor this median is an idle cruise constant.',
    )


def attacks(data):
    rows, at, time, elapsed = observed(data)
    meta = data['meta']
    warnings, webs, releases = [], [], defaultdict(list)
    mount_angles, mount_radii, speeds = defaultdict(list), [], []
    for key, entity in meta.items():
        n = entity['namedFields']
        owner = key[:2] + (n.get('petal_owner', 0),)
        source = meta.get(owner, {})
        mob = source.get('mob', {})
        history = rows.get(key, ())
        typ = n.get('projectile_type')
        if typ == 9 and mob.get('type') == 61:
            scale = SCALES[mob['rarity']]
            for row in history:
                if row[tracks.ATTACHED]:
                    mount = round(row[tracks.X] / scale, 3), round(row[tracks.Y] / scale, 3)
                    angle = ((row[tracks.ANGLE] + 32768) % 65536 - 32768) * math.tau / 65536
                    mount_angles[mount].append(angle)
                    mount_radii.append(row[tracks.RADIUS] / scale)
            for a, b in zip(history, history[1:]):
                if a[tracks.ATTACHED] and not b[tracks.ATTACHED]:
                    when = time(key, b[tracks.TICK])
                    if when is not None:
                        releases[owner, int(b[tracks.TICK])].append(
                            tracks.reference(data, key, b) | dict(
                                source=owner[2], rarity=mob['rarity'], angle=b[tracks.ANGLE]))
                delta = elapsed(key, a[tracks.TICK], b[tracks.TICK])
                if (not a[tracks.ATTACHED] and not b[tracks.ATTACHED]
                        and a[tracks.FULL] == b[tracks.FULL]
                        and b[tracks.TICK] == a[tracks.TICK] + 1
                        and delta is not None and .005 <= delta <= .1
                        and a[tracks.EXPLICIT] and b[tracks.EXPLICIT]):
                    speed = math.hypot(b[tracks.X] - a[tracks.X], b[tracks.Y] - a[tracks.Y]) / delta
                    if 5 < speed < 10000:
                        speeds.append(speed)
        if ((typ == 10 and mob.get('type') == 55)
                or ('web_flags' in n and mob.get('type') == 58)):
            dead = next((r for r in history if r[tracks.HEALTH] == 0), None)
            item = tracks.provenance(entity) | dict(
                handle=key[2], source=owner[2], rarity=mob['rarity'],
                radius=entity['radius'], radiusRatio=entity['radius'] / source['radius'],
                renderLayer=n.get('render_layer'), renderFlags=n.get('render_flags'),
                secondsUntilHealthZero=elapsed(key, entity['tick'], dead[tracks.TICK])
                if dead is not None else None)
            if typ == 10:
                jumps = []
                for a, b in zip(rows.get(owner, ()), rows.get(owner, ())[1:]):
                    distance = math.hypot(b[tracks.X] - a[tracks.X], b[tracks.Y] - a[tracks.Y])
                    delay = elapsed(key, entity['tick'], b[tracks.TICK])
                    if (a[tracks.FULL] == b[tracks.FULL]
                            and b[tracks.TICK] == a[tracks.TICK] + 1
                            and distance > 100 and delay is not None and 0 < delay < 1.5):
                        jumps.append(tracks.reference(data, owner, b) | dict(
                            secondsAfterWarning=delay, jump=distance,
                            distanceToWarning=math.hypot(b[tracks.X] - entity['x'],
                                                         b[tracks.Y] - entity['y'])))
                warnings.append(item | dict(jumps=jumps))
            else:
                source_row = at(owner, entity['tick'])
                webs.append(item | dict(webFlags=n['web_flags'],
                                        sourceState=int(source_row[tracks.STATE])
                                        if source_row is not None else None))
    release_intervals = defaultdict(list)
    sources = defaultdict(list)
    for (source, tick), shots in releases.items():
        sources[source].append((tick, shots[0]['serverTime'], shots[0]['rarity']))
    for values in sources.values():
        values.sort()
        for a, b in zip(values, values[1:]):
            if .1 < b[1] - a[1] < 10:
                release_intervals[b[2]].append(b[1] - a[1])
    return dict(
        beetle=dict(nativeProjectileType=10, warnings=len(warnings),
                    radiusRatios=tracks.distribution(r['radiusRatio'] for r in warnings),
                    firstVisibleToHealthZero=tracks.distribution(
                        r['secondsUntilHealthZero'] for r in warnings
                        if r['secondsUntilHealthZero'] is not None),
                    examples=[r for r in warnings if r['jumps']][:4],
                    limitation='Warning visibility can start after creation. Repeated-owner warnings '
                               'include visibility/aggro resets and do not identify attack cadence.'),
        wasp=dict(nativeProjectileType=9, releaseGroups=len(releases),
                  observedSimultaneousReleaseCounts=dict(sorted(Counter(map(len, releases.values())).items())),
                  normalizedMountAngles=[dict(x=x, y=y, **tracks.distribution(v))
                                         for (x, y), v in sorted(mount_angles.items())],
                  normalizedMissileRadius=tracks.distribution(mount_radii),
                  detachedSpeed=tracks.distribution(speeds),
                  releaseIntervals=[dict(rarity=r, **tracks.distribution(v))
                                    for r, v in sorted(release_intervals.items())],
                  completeReleaseExamples=[v for v in releases.values() if len(v) == 5][:2],
                  limitation='Sparse observations can split a five-shot release across ticks. '
                             'The rear (-20,0) mount is a pre-position placeholder.'),
        spider=dict(webs=len(webs), nativeWebFlags=sorted({r['webFlags'] for r in webs}),
                    radii=sorted({(r['rarity'], r['radius'], r['radiusRatio']) for r in webs}),
                    firstVisibleToHealthZero=tracks.distribution(
                        r['secondsUntilHealthZero'] for r in webs
                        if r['secondsUntilHealthZero'] is not None),
                    examples=webs[:3],
                    limitation='No giant Super web was recovered in this bounded observation set.'))


def equipment(data):
    meta, owners = data['meta'], defaultdict(list)
    radii, orbit_distances, surface_distances = defaultdict(list), defaultdict(list), defaultdict(list)
    for key, row in meta.items():
        if row.get('petal', {}).get('type') not in PETALS:
            continue
        owner = key[:2] + (row['namedFields'].get('petal_owner', 0),)
        if meta.get(owner, {}).get('mob', {}).get('type') == 63:
            owners[owner].append(key)
    maxima, complete, mismatches = defaultdict(Counter), defaultdict(Counter), 0
    examples = []
    for owner, petals in owners.items():
        rarity = meta[owner]['mob']['rarity']
        owner_rows = {int(row[tracks.TICK]): row
                      for row in tracks.samples(data['tracks'].get(owner, ()))}
        snapshots = defaultdict(dict)
        for key in petals:
            radii[meta[key]['petal']['type'], rarity].append(meta[key]['radius'])
            mismatches += meta[key]['petal']['rarity'] != rarity
            for row in tracks.samples(data['tracks'].get(key, ())):
                if row[tracks.HEALTH] > 0 and row[tracks.EXPLICIT] and int(row[tracks.OWNER]) == owner[2]:
                    snapshots[int(row[tracks.TICK])][key[2]] = row
                    source = owner_rows.get(int(row[tracks.TICK]))
                    if source is not None and source[tracks.EXPLICIT] and source[tracks.HEALTH] > 0:
                        distance = math.hypot(row[tracks.X] - source[tracks.X],
                                              row[tracks.Y] - source[tracks.Y])
                        orbit_distances[rarity].append(distance)
                        surface_distances[rarity].append(distance - source[tracks.RADIUS])
        if not snapshots:
            continue
        tick, ring = max(snapshots.items(), key=lambda item: len(item[1]))
        maxima[rarity][len(ring)] += 1
        types = Counter(meta[owner[:2] + (handle,)]['petal']['type'] for handle in ring)
        if len(ring) == min(10, 5 + rarity):
            composition = tuple(sorted(types.items()))
            complete[rarity][composition] += 1
            if len(examples) < 12:
                examples.append(dict(source=owner[2], rarity=rarity, tick=tick,
                                     types=dict(composition)))
    return dict(linkedOwners=len(owners), rarityMismatches=mismatches,
                petalRadii=[dict(type=kind, rarity=rarity, **tracks.distribution(values))
                            for (kind, rarity), values in sorted(radii.items())],
                orbitDistances=[dict(rarity=rarity, centerDistance=tracks.distribution(values),
                                     sourceSurfaceDistance=tracks.distribution(surface_distances[rarity]))
                                for rarity, values in sorted(orbit_distances.items())],
                maximumSimultaneous=[dict(rarity=r, histogram=dict(sorted(v.items())))
                                     for r, v in sorted(maxima.items())],
                completeRings=[dict(rarity=r, variants=[dict(types=dict(k), owners=n)
                                                       for k, n in v.items()])
                               for r, v in sorted(complete.items())], examples=examples,
                limitation='Partial rings reflect occlusion, attack/reload or bounded decoding; '
                           'maximum complete live rings establish the slot counts.')


def summarize(data, wire):
    geometry, chains = defaultdict(list), defaultdict(set)
    for key, entity in data['meta'].items():
        mob = entity.get('mob', {})
        kind, rarity = mob.get('type'), mob.get('rarity')
        if kind not in HEL:
            continue
        geometry[kind, rarity].append(entity['radius'] / SCALES[rarity])
        if kind == 59:
            chains[key].add(key[2])
        if kind == 60:
            head = entity['namedFields'].get('petal_owner', 0)
            head_key = key[:2] + (head,)
            if data['meta'].get(head_key, {}).get('mob', {}).get('type') == 59:
                chains[head_key].add(key[2])
    return dict(
        schema='world.hel-mob-audit/1', recording='data/local/recording/Hel',
        eventsSha256=wire.get('eventsSha256'), recordedBuild=BUILD,
        wireDiagnostics=wire.get('diagnostics', {}),
        geometry=[dict(type=kind, sid=HEL[kind], rarity=rarity,
                       normalizedRadius=tracks.distribution(v))
                  for (kind, rarity), v in sorted(geometry.items())],
        stableDefinition='Eight adjacent ticks, 5..100ms, same health/state/full epoch, '
                         'positive health, explicit position updates, speed>5, max/min<1.02, '
                         'last full within300 ticks.',
        stableSpeeds=motion(data), healthyIdleMotion=healthy_idle_motion(data),
        beetleTurning=beetle_turns(data),
        attacks=attacks(data), gambler=equipment(data),
        centipedeObservedChainSizes=dict(sorted(Counter(map(len, chains.values())).items())),
        limitations=[
            'Bounded entity observations are not a complete authoritative replay.',
            'First visibility/deletion is not necessarily birth/death; health-zero is the live boundary.',
            'State and movement do not identify an aggro target or server AI constants.',
            'Rarities7..9, massive Centipedes, Square and giant Spider webs were not observed.',
            'No authentication data, raw frames, names or combat-number values are exported.',
        ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--recording', type=Path, default=ROOT / 'data/local/recording/Hel')
    parser.add_argument('--prefix', type=Path, default=Path('/tmp/hel'))
    parser.add_argument('--export', action='store_true')
    parser.add_argument('--entities', type=Path)
    parser.add_argument('--output', type=Path, default=ROOT / 'docs/protocol/evidence/hel-mob-audit.json')
    args = parser.parse_args()
    wire_path = Path(str(args.prefix) + '-wire.json')
    wire = export_recording(args.recording, args.prefix) if args.export else (
        json.loads(wire_path.read_text()) if wire_path.exists() else {})
    entities = args.entities or Path(str(args.prefix) + '-entities.ndjson')
    data = tracks.extract(entities, PETALS)
    result = summarize(data, wire)
    if result['eventsSha256'] is None:
        with (args.recording / 'events.ndjson').open('rb') as source:
            result['eventsSha256'] = hashlib.file_digest(source, 'sha256').hexdigest()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(f'Wrote {args.output}: {len(data["meta"])} entities, {len(data["clocks"])} clock ticks')


if __name__ == '__main__':
    main()
