"""Retain bounded natural-acquisition candidates, excluding colony offspring.

State changes alone cannot prove sight acquisition. These edges require four
preceding passive publications, full health and no generation/full reset, then
match the nearest observed flower on that same physical websocket timeline.
"""

import argparse
from bisect import bisect_right
from collections import defaultdict
import json
import math
from pathlib import Path
import pickle
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.recording.audit.jungle_ant_motion import (
    ANGLE, FULL, HEALTH, OWNER, STATE, TICK, X, Y, KINDS, reference, samples,
)


def analyze(data, connection):
    flowers = {}
    for key in data["players"]:
        if key in data["meta"] or key[0] != connection:
            continue
        rows = samples(data["tracks"].get(key, ()))
        flowers[key] = [row[TICK] for row in rows], rows
    groups = defaultdict(list)
    for key, meta in data["meta"].items():
        if key[0] != connection or meta["mob"]["type"] not in (23, 47):
            continue
        rows = samples(data["tracks"].get(key, ()))
        passive = 0
        for a, b in zip(rows, rows[1:]):
            passive = passive + 1 if a[STATE] == 0 and a[HEALTH] == 255 else 0
            if not (0 < b[TICK]-a[TICK] <= 6 and a[FULL] == b[FULL]
                    and a[STATE] == 0 and b[STATE] == 1 and a[HEALTH] == b[HEALTH] == 255
                    and b[OWNER] < 65536 and passive >= 4):
                continue
            candidates = []
            for flower, (ticks, history) in flowers.items():
                if flower[:2] != key[:2]:
                    continue
                ia, ib = bisect_right(ticks, a[TICK])-1, bisect_right(ticks, b[TICK])-1
                if ia < 0 or ib < 0 or a[TICK]-ticks[ia] > 6 or b[TICK]-ticks[ib] > 6:
                    continue
                p, q = history[ia], history[ib]
                before = math.hypot(a[X]-p[X], a[Y]-p[Y])
                after = math.hypot(b[X]-q[X], b[Y]-q[Y])
                difference = abs(math.remainder(b[ANGLE]*math.tau/65536 -
                    math.atan2(q[Y]-b[Y], q[X]-b[X]), math.tau))
                candidates.append((after, before, difference, flower, p, q))
            if not candidates:
                continue
            after, before, difference, flower, p, q = min(candidates)
            if not (after < 5000 and before > after):
                continue
            groups[meta["mob"]["type"], meta["mob"]["rarity"]].append(dict(
                before=reference(data, key, a), after=reference(data, key, b),
                flowerHandle=flower[2], flowerBeforePosition=[p[X], p[Y]],
                flowerAfterPosition=[q[X], q[Y]], mobBeforePosition=[a[X], a[Y]],
                mobAfterPosition=[b[X], b[Y]], beforeDistance=before, afterDistance=after,
                postTurnDirectionErrorRadians=difference, passivePublications=passive))
    return dict(schema="recording.jungle-aggro-edges/1", connection=connection,
        groups=[dict(mob=KINDS[k], type=k, rarity=r, edges=rows)
                for (k, r), rows in sorted(groups.items())],
        limitations=["Nearest observed flower is a candidate target, not an exposed AI target.",
            "Unseen allies, remote damage, Poo, growth, and publication order remain possible confounders.",
            "The sentinel-sized owner filter excludes observed colony offspring, not every remote provocation.",
            "A before/after distance is not an exact threshold bracket when the AI updates at a different phase."])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--connection", default="page:37641.76")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    with args.cache.open("rb") as stream:
        data = pickle.load(stream)
    args.output.write_text(json.dumps(analyze(data, args.connection), indent=2) + "\n")
    print("Wrote", args.output)


if __name__ == "__main__":
    main()
