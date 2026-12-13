"""Audit owner-relative summon motion using sanitized jungle_dec12 observations.

Only coordinates, native clock/provenance and summon descriptors are retained.
Owner transforms are selected by the complete owner handle on the same physical
connection and epoch. This deliberately does not merge websocket timelines.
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
    ANGLE, EFFECT, EXPLICIT, FULL, HEALTH, KINDS, OWNER, RADIUS, STATE, TICK, X, Y,
    distribution, reference, samples,
)


def analyze(data, entities):
    owned = {key for key, meta in data["meta"].items()
             if meta["mob"].get("flags", 0) & 1}
    owners = {key[:2] + (int(row[OWNER]),)
              for key in owned for row in samples(data["tracks"].get(key, ()))
              if row[OWNER]}
    updates = defaultdict(list)
    for line in entities.open():
        row = json.loads(line)
        key = row["connection"], row["epoch"], row["handle"]
        if key not in owners:
            continue
        n = row.get("namedFields", {})
        x, y = n.get("position_x", n.get("x")), n.get("position_y", n.get("y"))
        if x is not None or y is not None:
            updates[key].append((row["tick"], row["sequence"], x, y))
    transforms = {}
    for key, rows in updates.items():
        x = y = None
        result = {}
        for tick, sequence, nx, ny in sorted(rows):
            if nx is not None:
                x = nx
            if ny is not None:
                y = ny
            if x is not None and y is not None:
                result[tick] = (x, y)
        ticks = sorted(result)
        transforms[key] = ticks, [result[tick] for tick in ticks]
    metrics, examples, census = defaultdict(lambda: defaultdict(list)), defaultdict(list), defaultdict(int)
    for key in sorted(owned):
        descriptor = data["meta"][key]["mob"]
        census[descriptor["type"], descriptor["rarity"]] += 1
        rows = samples(data["tracks"].get(key, ()))
        for a, b in zip(rows, rows[1:]):
            t0 = data["clocks"].get(key[:2] + (int(a[TICK]),))
            t1 = data["clocks"].get(key[:2] + (int(b[TICK]),))
            if not (t0 is not None and t1 is not None and .005 <= t1-t0 <= .35
                    and 0 < b[TICK]-a[TICK] <= 6 and a[FULL] == b[FULL]
                    and a[EXPLICIT] and b[EXPLICIT] and a[HEALTH] == b[HEALTH] > 0
                    and a[STATE] == b[STATE] and a[EFFECT] == b[EFFECT] == 0
                    and a[OWNER] == b[OWNER]):
                continue
            owner_key = key[:2] + (int(b[OWNER]),)
            ticks, positions = transforms.get(owner_key, ([], []))
            index = bisect_right(ticks, b[TICK])-1
            if index < 0 or b[TICK]-ticks[index] > 6:
                continue
            ox, oy = positions[index]
            dx, dy = b[X]-a[X], b[Y]-a[Y]
            tx, ty = ox-b[X], oy-b[Y]
            travel, distance = math.hypot(dx, dy), math.hypot(tx, ty)
            if not (distance > 0 and travel > 0):
                continue
            speed = travel/(t1-t0)
            if speed > 2000:
                continue
            cosine = (dx*tx+dy*ty)/(travel*distance)
            bucket = descriptor["type"], descriptor["rarity"], int(b[STATE])
            metrics[bucket]["distance"].append(distance)
            metrics[bucket]["speed"].append(speed)
            metrics[bucket]["towardOwnerCosine"].append(cosine)
            if cosine > .99 and speed > 250:
                metrics[bucket]["fastTowardOwnerDistance"].append(distance)
                if len(examples[bucket]) < 8:
                    examples[bucket].append(reference(data, key, b) | dict(
                        ownerHandle=owner_key[2], ownerPositionTick=ticks[index],
                        ownerPosition=[ox, oy], position=[b[X], b[Y]],
                        distance=distance, speed=speed, towardOwnerCosine=cosine,
                        radius=b[RADIUS], angleU16=b[ANGLE]))
    return dict(schema="recording.jungle-summons/1",
        census=[dict(mob=KINDS[k], type=k, rarity=r, physicalSocketHandles=n)
                for (k, r), n in sorted(census.items())],
        ownerHandles=len(owners), observedOwnerHandles=len(transforms),
        motion=[dict(mob=KINDS[k], type=k, rarity=r, state=s,
                     **{name: distribution(values) for name, values in values.items()},
                     examples=examples[k, r, s])
                for (k, r, s), values in sorted(metrics.items())],
        limitations=["Owner coordinates must be observed on the same connection and epoch.",
                     "Native state 0 includes idle wandering and owner following.",
                     "Near-radial travel alone does not identify a follow state.",
                     "No target handle or hidden AI timer is exposed by this decoder.",
                     "Repeated socket observations are not independent trials."])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--entities", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    with args.cache.open("rb") as stream:
        data = pickle.load(stream)
    result = analyze(data, args.entities)
    args.output.write_text(json.dumps(result, indent=2) + "\n")
    print("Wrote", args.output, "with", len(result["motion"]), "motion groups")


if __name__ == "__main__":
    main()
