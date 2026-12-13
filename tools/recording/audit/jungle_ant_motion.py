"""Measure ant/termite motion from sanitized jungle_dec12 entity observations."""

import argparse
from array import array
from bisect import bisect_right
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import pickle

KINDS = {7: 'ant_soldier', 10: 'beetle', 23: 'fire_ant_soldier',
         25: 'sandstorm', 32: 'digger', 37: 'fire_ant_baby', 38: 'fire_ant_worker',
         39: 'fire_ant_queen', 41: 'fire_ant_egg', 45: 'termite_baby',
         46: 'termite_worker', 47: 'termite_soldier', 48: 'termite_overmind',
         50: 'termite_egg'}
FIELDS = {'position_x', 'position_y', 'x', 'y', 'radius', 'angle', 'health',
          'mob_state', 'mob_flags', 'petal_owner', 'effect_flags', 'flower_flags'}
TICK, X, Y, ANGLE, HEALTH, STATE, RADIUS, OWNER, FULL, SEQ, OFFSET, FLAGS, EFFECT, EXPLICIT, RELATIVE = range(15)
STRIDE = 15


def distribution(values):
    values = sorted(values)
    if not values:
        return dict(samples=0)
    return dict(samples=len(values), minimum=values[0], maximum=values[-1],
                percentiles={str(p): values[int((len(values) - 1) * p / 100)]
                             for p in (10, 25, 50, 75, 90, 99)})


def extract(path):
    meta, clocks, players, updates, observed = {}, {}, set(), defaultdict(list), Counter()
    for line in path.open():
        row = json.loads(line)
        key = row['connection'], row['epoch'], row['handle']
        n = row.get('namedFields', {})
        if 'monotonic_milliseconds' in n:
            clocks[key[:2] + (row['tick'],)] = n['monotonic_milliseconds'] / 1000
        if 'flower_flags' in n or 'equipment' in n or 'gaze' in n:
            players.add(key)
        if n.get('view_follow'):
            players.add(key[:2] + (n['view_follow'],))
        mob = row.get('mob', {})
        if mob.get('type') in KINDS and row.get('flags', 0) & 2:
            observed[mob['type']] += 1
            meta.setdefault(key, row)
        if key not in meta and key not in players:
            continue
        values = {name: value for name, value in n.items() if name in FIELDS}
        if 'x' in values:
            values['position_x'] = values.pop('x')
        if 'y' in values:
            values['position_y'] = values.pop('y')
        if not values:
            continue
        updates[key].append((row['tick'], row['sequence'], row['offset'],
                            row.get('flags', 0) & 2 != 0, row['relativeMs'], values))
    tracks = {}
    for key, rows in updates.items():
        state = dict(position_x=math.nan, position_y=math.nan, angle=0, health=255,
                     mob_state=0, radius=0, petal_owner=0, full=-1000000,
                     mob_flags=0, effect_flags=0)
        track = array('d')
        for tick, sequence, offset, full, relative, n in sorted(rows):
            state.update(n)
            if full:
                state['full'] = tick
            if not math.isfinite(state['position_x'] + state['position_y']):
                continue
            values = (tick, state['position_x'], state['position_y'], state['angle'],
                      state['health'], state['mob_state'], state['radius'],
                      state['petal_owner'], state['full'], sequence, offset,
                      state['mob_flags'], state['effect_flags'],
                      int('position_x' in n and 'position_y' in n), relative)
            if track and track[-STRIDE] == tick:
                track[-STRIDE:] = array('d', values)
            else:
                track.extend(values)
        tracks[key] = track
    return dict(meta=meta, clocks=clocks, players=players, tracks=tracks,
                observed=dict(observed))


def samples(track):
    return [track[i:i + STRIDE] for i in range(0, len(track), STRIDE)]


def reference(data, key, row):
    return dict(connection=key[0], epoch=key[1], handle=key[2], tick=int(row[TICK]),
                sequence=int(row[SEQ]), offset=int(row[OFFSET]), relativeMs=row[RELATIVE],
                serverSeconds=data['clocks'].get(key[:2] + (int(row[TICK]),)))


def summarize(data):
    speeds, stable, witnesses, turns = defaultdict(list), defaultdict(list), defaultdict(list), defaultdict(list)
    aggro = defaultdict(list)
    player_tracks = {key: samples(data['tracks'].get(key, ())) for key in data['players']}
    players = {key: ([row[TICK] for row in rows], rows) for key, rows in player_tracks.items()}
    census = Counter()
    for key, meta in data['meta'].items():
        mob = meta['mob']
        owned = bool(mob.get('flags', 0) & 1)
        group = mob['type'], mob['rarity'], owned
        census[group] += 1
        rows = samples(data['tracks'].get(key, ()))
        run = []
        for a, b in zip(rows, rows[1:]):
            t0 = data['clocks'].get(key[:2] + (int(a[TICK]),))
            t1 = data['clocks'].get(key[:2] + (int(b[TICK]),))
            if not (t0 is not None and t1 is not None and .005 <= t1 - t0 <= .35
                    and 0 < b[TICK] - a[TICK] <= 6 and a[FULL] == b[FULL]
                    and a[EXPLICIT] and b[EXPLICIT] and a[HEALTH] == b[HEALTH] > 0
                    and a[STATE] == b[STATE] and a[EFFECT] == b[EFFECT] == 0):
                run = []
                continue
            speed = math.hypot(b[X] - a[X], b[Y] - a[Y]) / (t1 - t0)
            state = int(b[STATE])
            if speed >= 10000:
                run = []
                continue
            bucket = group + (state,)
            speeds[bucket].append(speed)
            omega = ((b[ANGLE] - a[ANGLE] + 32768) % 65536 - 32768) * math.tau / 65536 / (t1 - t0)
            turns[bucket].append(abs(omega))
            run.append((b[TICK], speed, b))
            run = run[-8:]
            if len(run) == 8 and min(r[1] for r in run) > 5 and max(r[1] for r in run) / min(r[1] for r in run) < 1.02:
                stable[bucket].append(speed)
                if len(witnesses[bucket]) < 2:
                    witnesses[bucket].append(dict(start=reference(data, key, run[0][2]),
                        end=reference(data, key, b), speedRange=[min(r[1] for r in run), max(r[1] for r in run)],
                        radius=b[RADIUS], normalizedHealth=b[HEALTH]))
        if owned or mob['type'] not in (23, 47):
            continue
        for a, b in zip(rows, rows[1:]):
            if not (0 < b[TICK] - a[TICK] <= 6 and a[FULL] == b[FULL] and
                    a[STATE] == 0 and int(b[STATE]) & 1 and a[HEALTH] == b[HEALTH] == 255):
                continue
            candidates = []
            for player, (ticks, history) in players.items():
                if player[:2] != key[:2]:
                    continue
                ia, ib = bisect_right(ticks, a[TICK]) - 1, bisect_right(ticks, b[TICK]) - 1
                if ia < 0 or ib < 0:
                    continue
                x, y = history[ia], history[ib]
                if a[TICK] - x[TICK] > 2 or b[TICK] - y[TICK] > 2:
                    continue
                before, after = math.hypot(a[X] - x[X], a[Y] - x[Y]), math.hypot(b[X] - y[X], b[Y] - y[Y])
                if after < before and x[HEALTH] > 0 and y[HEALTH] > 0:
                    candidates.append((after, before, player[2], b[TICK] - y[TICK]))
            if candidates:
                after, before, player, age = min(candidates)
                aggro[group].append(reference(data, key, b) | dict(before=before, after=after,
                    candidateFlower=player, flowerPositionAgeTicks=age, radius=b[RADIUS]))
    return dict(schema='recording.jungle-ant-motion/1', clockTicks=len(data['clocks']),
        census=[dict(type=k, mob=KINDS[k], rarity=r, owned=o, handles=n) for (k,r,o),n in sorted(census.items())],
        speeds=[dict(type=k,mob=KINDS[k],rarity=r,owned=o,state=s,**distribution(v),
                     absoluteTurning=distribution(turns[k,r,o,s])) for (k,r,o,s),v in sorted(speeds.items())],
        stableSpeeds=[dict(type=k,mob=KINDS[k],rarity=r,owned=o,state=s,**distribution(v),
                     witnesses=witnesses[k,r,o,s]) for (k,r,o,s),v in sorted(stable.items())],
        aggroCandidates=[dict(type=k,mob=KINDS[k],rarity=r,owned=o,samples=len(v),
            witnesses=sorted(v,key=lambda r:r['after'],reverse=True)[:8]) for (k,r,o),v in sorted(aggro.items())],
        method='Successive explicit x+y updates (1..6 server ticks, <=350ms) / build-specific server monotonic time. Eight-update '
               'speed platforms require unchanged health/state/full-record window and no effect flags. '
               'Physical connections, epochs and complete generation-bearing handles remain separate.',
        limitations=['Full layouts are partly recovered; this is not a complete world replay.',
                     'State changes do not identify targets or prove natural detection.',
                     'Aggro candidates can include unseen allies, remote petal provocation, Poo and shared damage.',
                     'Owned status uses native mob flag bit1; owner link alone is not used as allegiance.',
                     'Steady motion may still include collisions; distribution tails are not official constants.'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--entities', type=Path)
    parser.add_argument('--cache', type=Path, required=True)
    parser.add_argument('--reuse-cache', action='store_true')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.reuse_cache:
        with args.cache.open('rb') as stream:
            data = pickle.load(stream)
    else:
        data = extract(args.entities)
        with args.cache.open('wb') as stream:
            pickle.dump(data, stream)
    result = summarize(data)
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    print('Wrote',args.output,'with',len(data['meta']),'mob tracks')


if __name__ == '__main__':
    main()
