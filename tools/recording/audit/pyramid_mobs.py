"""Measure Pyramid mob motion and state transitions from the captured protocol.

The checked candidate decoder preserves stops and boundary provenance. Server
monotonic time is used for durations; socket arrival time is only a locator.
"""

import argparse
import bisect
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import pickle
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from tools.recording.analyze import decoded_frames, read_events
from tools.recording.audit.factory_wire import observations
from tools.recording.specification import load_recording_spec

MOBS = {67: "beetle_nazar", 77: "beetle_mummy", 78: "beetle_pharaoh", 79: "tomb"}
BUILD = "f7110071a60f81ca27e12ce7fd823fc74b22eb96"
EVENTS_SHA256 = "3642c8b962843a59c0c141497da28d40f66fbe1087de08687011a408ec9a3a51"
FIELDS = {"position_x", "position_y", "x", "y", "angle", "health", "radius",
          "mob_state", "mob_flags", "effect_flags", "render_flags", "render_layer",
          "petal_owner"}


def distribution(values):
    values = sorted(values)
    if not values:
        return {"samples": 0}
    return dict(samples=len(values), minimum=values[0], maximum=values[-1],
                percentiles={str(p): values[int((len(values) - 1) * p / 100)]
                             for p in (10, 25, 50, 75, 90, 99)})


def extract(recording, spec_path, connections):
    spec = load_recording_spec(spec_path)
    if spec.build_hash != BUILD:
        raise ValueError("Pyramid audit needs the recorded f7110071 specification")
    digest = hashlib.file_digest((recording / "events.ndjson").open("rb"), "sha256").hexdigest()
    if digest != EVENTS_SHA256:
        raise ValueError("Pyramid recording identity changed")
    catalog = json.loads((ROOT / "data/catalog/catalog.json").read_text())
    registries = {name: {row["id"] for row in catalog[name + "s"]} for name in ("mob", "petal")}
    known, meta, players, clocks = defaultdict(set), {}, set(), {}
    updates, deleted, counts = defaultdict(list), defaultdict(list), Counter()
    for frame in decoded_frames(read_events(recording), build=spec):
        if frame.get("connection") not in connections or "world" not in frame:
            continue
        connection, world = frame["connection"], frame["world"]
        group = connection, world["epoch"]
        rows, stops, discarded = observations(frame, spec, known[group], registries)
        counts["worldFrames"] += 1
        counts["parseStops"] += len(stops)
        counts["discardedCandidates"] += discarded
        for handle in world["deleted"]:
            deleted[group + (handle,)].append(world["tick"])
        for row in rows:
            n = row.get("namedFields", {})
            key = group + (row["handle"],)
            if "monotonic_milliseconds" in n:
                clocks[group + (world["tick"],)] = n["monotonic_milliseconds"] / 1000
            if n.get("view_follow"):
                players.add(group + (n["view_follow"],))
            if {"flower_flags", "equipment", "gaze"} & n.keys():
                players.add(key)
            if row.get("mob", {}).get("type") in MOBS:
                meta.setdefault(key, dict(mob=row["mob"], sequence=frame["sequence"],
                                          tick=world["tick"], offset=row["offset"]))
            if key not in meta and key not in players:
                continue
            values = {name: value for name, value in n.items() if name in FIELDS}
            for name in ("x", "y"):
                if name in values:
                    values["position_" + name] = values.pop(name)
            if not values:
                continue
            updates[key].append(dict(tick=world["tick"], sequence=frame["sequence"],
                                     offset=row["offset"], endOffset=row["endOffset"],
                                     relativeMs=frame.get("relativeMs"), fields=values,
                                     full=bool(row.get("flags", 0) & spec.full_flag)))
            counts["selectedRecords"] += 1
        if counts["worldFrames"] % 2000 == 0:
            print(dict(counts), file=sys.stderr, flush=True)
    tracks = {}
    for key, rows in updates.items():
        state = dict(position_x=math.nan, position_y=math.nan, angle=0, health=255,
                     radius=0, mob_state=0, mob_flags=0, effect_flags=0,
                     petal_owner=0, render_flags=0, render_layer=0, full_tick=-1)
        samples = {}
        for row in sorted(rows, key=lambda item: (item["tick"], item["sequence"], item["offset"])):
            fields = row["fields"]
            state.update(fields)
            if row["full"]:
                state["full_tick"] = row["tick"]
            if not math.isfinite(state["position_x"] + state["position_y"]):
                continue
            samples[row["tick"]] = dict(state, **{k: v for k, v in row.items() if k != "fields"},
                                        explicitXY="position_x" in fields and "position_y" in fields,
                                        explicitAngle="angle" in fields)
        tracks[key] = list(samples.values())
    return dict(meta=meta, tracks=tracks, clocks=clocks, players=players,
                deleted=dict(deleted), counts=dict(counts), eventsSha256=digest)


def reference(data, key, row):
    return dict(connection=key[0], epoch=key[1], handle=key[2],
                **{name: row[name] for name in ("tick", "sequence", "offset", "endOffset",
                                               "relativeMs") if name in row},
                serverSeconds=data["clocks"].get(key[:2] + (row["tick"],)),
                position=[row["position_x"], row["position_y"]])


def lifecycles(data):
    clocks = data["clocks"]
    undead, emerging, shells, releases = defaultdict(list), [], [], []
    openings = []
    pharaoh = []
    for key, meta in data["meta"].items():
        if meta["mob"]["type"] == 78:
            pharaoh.extend((clocks[key[:2] + (row["tick"],)], row, key)
                           for row in data["tracks"].get(key, [])
                           if key[:2] + (row["tick"],) in clocks)
    pharaoh.sort(key=lambda item: item[0])
    pharaoh_times = [item[0] for item in pharaoh]
    for key, meta in data["meta"].items():
        kind, rarity = meta["mob"]["type"], meta["mob"]["rarity"]
        track = data["tracks"].get(key, [])
        started = None
        for before, row in zip(track, track[1:]):
            t0 = clocks.get(key[:2] + (before["tick"],))
            t1 = clocks.get(key[:2] + (row["tick"],))
            if t0 is None or t1 is None:
                continue
            if not before["effect_flags"] & 16 and row["effect_flags"] & 16 and (
                    0 < t1 - t0 < .4 and before["full_tick"] == row["full_tick"]):
                started = row
            if started and row["health"] == 0:
                undead[kind, rarity].append(dict(
                    start=reference(data, key, started), end=reference(data, key, row),
                    seconds=t1 - clocks[key[:2] + (started["tick"],)],
                    health=started["health"], effect=started["effect_flags"]))
                started = None
        underground = next((row for row in track if row["effect_flags"] & 8), None)
        if kind == 77 and underground:
            start = reference(data, key, underground)
            if start["serverSeconds"] is not None:
                after = [row for row in track if row["tick"] > underground["tick"]]
                surface = next((row for row in after if not row["effect_flags"] & 8), None)
                death = next((row for row in after if row["health"] == 0), None)
                witness = dict(start=start, health=underground["health"],
                               effect=underground["effect_flags"])
                for name, row in (("surface", surface), ("death", death)):
                    if row:
                        witness[name] = reference(data, key, row)
                        if witness[name]["serverSeconds"] is not None:
                            witness[name + "Seconds"] = (
                                witness[name]["serverSeconds"] - start["serverSeconds"])
                index = bisect.bisect_left(pharaoh_times, start["serverSeconds"])
                candidates = pharaoh[max(0, index - 1):index + 1]
                if candidates:
                    t, row, parent_key = min(candidates, key=lambda item: abs(
                        item[0] - start["serverSeconds"]))
                    if abs(t - start["serverSeconds"]) < .26:
                        witness["pharaoh"] = reference(data, parent_key, row)
                        witness["parentDistance"] = math.hypot(
                            row["position_x"] - underground["position_x"],
                            row["position_y"] - underground["position_y"])
                emerging.append(witness)
        if kind != 79:
            continue
        zero = next((row for row in track if row["health"] == 0), None)
        if not zero:
            continue
        start = reference(data, key, zero)
        fields = ("health", "render_flags", "mob_flags", "mob_state")
        opening = dict(start=start, state={name: zero[name] for name in fields})
        before = next((row for row in reversed(track) if row["tick"] < zero["tick"]), None)
        if before:
            opening["before"] = dict(reference=reference(data, key, before),
                                     state={name: before[name] for name in fields})
        openings.append(opening)
        if start["serverSeconds"] is None:
            continue
        deletion = next((tick for tick in data["deleted"].get(key, [])
                         if tick > zero["tick"] and key[:2] + (tick,) in clocks), None)
        if deletion:
            shells.append(dict(start=start, deleteTick=deletion,
                               seconds=clocks[key[:2] + (deletion,)] - start["serverSeconds"]))
        for child_key, child_meta in data["meta"].items():
            if child_key[:2] != key[:2] or child_meta["mob"]["type"] not in (77, 78):
                continue
            for row in data["tracks"].get(child_key, []):
                t = clocks.get(child_key[:2] + (row["tick"],))
                if t is None or not row["full"] or not 0 <= t - start["serverSeconds"] < .3:
                    continue
                distance = math.hypot(row["position_x"] - zero["position_x"],
                                      row["position_y"] - zero["position_y"])
                if distance <= 35:
                    releases.append(dict(tomb=start, tombRarity=rarity,
                                         child=reference(data, child_key, row),
                                         childRarity=child_meta["mob"]["rarity"],
                                         childType=child_meta["mob"]["type"], distance=distance))
                    break
    births = sorted(row["start"]["serverSeconds"] for row in emerging)
    consecutive_birth_gaps = [b - a for a, b in zip(births, births[1:]) if .7 < b - a < 1.3]
    return dict(
        undead=[dict(mob=MOBS[k], rarity=r, **distribution([row["seconds"] for row in rows]),
                     witnesses=rows[:3]) for (k, r), rows in sorted(undead.items())],
        pharaohEmergence=dict(
            observed=len(emerging),
            adjacentBirthGapsSeconds=distribution(consecutive_birth_gaps),
            undergroundSeconds=distribution([row["surfaceSeconds"] for row in emerging
                                             if "surfaceSeconds" in row]),
            lifetimeSeconds=distribution([row["deathSeconds"] for row in emerging
                                         if "deathSeconds" in row]),
            parentDistance=distribution([row["parentDistance"] for row in emerging
                                         if "parentDistance" in row]),
            witnesses=emerging),
        tombShells=dict(**distribution([row["seconds"] for row in shells]), witnesses=shells),
        tombOpenings=dict(observed=len(openings), witnesses=openings),
        tombReleaseWitnesses=releases)


def idle_pulses(data):
    periods, witnesses = defaultdict(list), defaultdict(list)
    for key, meta in data["meta"].items():
        kind = meta["mob"]["type"]
        if kind not in (67, 77, 78):
            continue
        run, peaks = [], []
        for before, row in zip(data["tracks"].get(key, []), data["tracks"].get(key, [])[1:]):
            t0 = data["clocks"].get(key[:2] + (before["tick"],))
            t1 = data["clocks"].get(key[:2] + (row["tick"],))
            if (t0 is None or t1 is None or not .01 < t1 - t0 < .3 or
                    before["full_tick"] != row["full_tick"] or before["health"] != 255 or
                    row["health"] != 255 or before["mob_state"] != 0 or row["mob_state"] != 0 or
                    not before["explicitXY"] or not row["explicitXY"]):
                run, peaks = [], []
                continue
            speed = math.hypot(row["position_x"] - before["position_x"],
                               row["position_y"] - before["position_y"]) / (t1 - t0)
            if speed > 160:
                run, peaks = [], []
                continue
            run.append((t1, speed, row))
            run = run[-3:]
            if len(run) < 3 or not (run[-2][1] > 100 and
                                   run[-3][1] < run[-2][1] >= run[-1][1]):
                continue
            peak = run[-2]
            if peaks and peak[0] - peaks[-1][0] < 1:
                if peak[1] > peaks[-1][1]:
                    peaks[-1] = peak
                continue
            if peaks and 2 < peak[0] - peaks[-1][0] < 5:
                duration = peak[0] - peaks[-1][0]
                periods[kind].append(duration)
                if len(witnesses[kind]) < 5:
                    witnesses[kind].append(dict(
                        start=reference(data, key, peaks[-1][2]),
                        end=reference(data, key, peak[2]), seconds=duration, peakSpeed=peak[1]))
            peaks.append(peak)
    return [dict(mob=MOBS[kind], **distribution(values), witnesses=witnesses[kind])
            for kind, values in sorted(periods.items())]


def summarize(data):
    speeds, stable, turns, witnesses = defaultdict(list), defaultdict(list), defaultdict(list), defaultdict(list)
    transitions, undead, stationary, census = [], [], [], Counter()
    clocks = data["clocks"]
    for key, meta in data["meta"].items():
        mob = meta["mob"]
        kind, rarity = mob["type"], mob["rarity"]
        census[kind, rarity] += 1
        track = data["tracks"].get(key, [])
        run = []
        for before, row in zip(track, track[1:]):
            t0 = clocks.get(key[:2] + (before["tick"],))
            t1 = clocks.get(key[:2] + (row["tick"],))
            if t0 is None or t1 is None or not .005 <= t1 - t0 <= .4:
                run = []
                continue
            if row["full_tick"] != before["full_tick"]:
                run = []
                continue
            if before["mob_state"] != row["mob_state"]:
                transitions.append(dict(mob=MOBS[kind], rarity=rarity,
                                        before=reference(data, key, before),
                                        after=reference(data, key, row),
                                        states=[before["mob_state"], row["mob_state"]],
                                        health=[before["health"], row["health"]]))
            if before["effect_flags"] != row["effect_flags"]:
                undead.append(dict(mob=MOBS[kind], rarity=rarity,
                                   before=reference(data, key, before),
                                   after=reference(data, key, row),
                                   effects=[before["effect_flags"], row["effect_flags"]],
                                   health=[before["health"], row["health"]]))
            if not row["explicitXY"] or not before["explicitXY"]:
                run = []
                continue
            dt = t1 - t0
            speed = math.hypot(row["position_x"] - before["position_x"],
                               row["position_y"] - before["position_y"]) / dt
            bucket = kind, rarity, row["mob_state"], bool(row["effect_flags"] & 16)
            if before["mob_state"] != row["mob_state"] or before["health"] != row["health"]:
                run = []
                continue
            speeds[bucket].append(speed)
            turns[bucket].append(abs(math.remainder(
                (row["angle"] - before["angle"]) * math.tau / 65536, math.tau)) / dt)
            run.append((speed, before, row))
            run = run[-6:]
            if len(run) == 6 and min(item[0] for item in run) > 20 and (
                    max(item[0] for item in run) / min(item[0] for item in run) < 1.02):
                stable[bucket].append(speed)
                if len(witnesses[bucket]) < 3:
                    witnesses[bucket].append(dict(start=reference(data, key, run[0][1]),
                                                 end=reference(data, key, row),
                                                 speed=speed, radius=row["radius"]))
        if kind == 79 and track:
            stationary.append(dict(rarity=rarity, first=reference(data, key, track[0]),
                                   last=reference(data, key, track[-1]),
                                   extent=[max(row["position_x"] for row in track) -
                                           min(row["position_x"] for row in track),
                                           max(row["position_y"] for row in track) -
                                           min(row["position_y"] for row in track)]))
    return dict(
        schema="world.pyramid-mob-audit/1", buildHash=BUILD, eventsSha256=data["eventsSha256"],
        source="data/local/recording/Pyramid", counts=data["counts"], clockTicks=len(clocks),
        census=[dict(mob=MOBS[k], type=k, rarity=r, handles=n) for (k, r), n in sorted(census.items())],
        speeds=[dict(mob=MOBS[k], rarity=r, state=s, undead=u, **distribution(values),
                     absoluteTurning=distribution(turns[k, r, s, u]))
                for (k, r, s, u), values in sorted(speeds.items())],
        stableSpeeds=[dict(mob=MOBS[k], rarity=r, state=s, undead=u, **distribution(values),
                           witnesses=witnesses[k, r, s, u])
                      for (k, r, s, u), values in sorted(stable.items())],
        stateTransitions=dict(observed=len(transitions), witnesses=transitions[:12]),
        effectTransitions=dict(observed=len(undead), witnesses=undead[:12]),
        tombTracks=stationary, lifecycles=lifecycles(data), idlePulses=idle_pulses(data),
        limitations=[
            "Checked cursor and nonoverlapping boundary candidates; parse stops remain incomplete coverage.",
            "Socket histories remain independent; repeated full records are visibility boundaries, not births.",
            "All motion uses explicit XY updates and monotonic server clocks, never arrival time.",
            "Stable motion can still contain slows or contact forces; maxima are not declared official constants.",
            "Unobserved rarities and summon/death probabilities cannot be measured from this recording.",
        ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--recording", type=Path, default=ROOT / "data/local/recording/Pyramid")
    parser.add_argument("--spec", type=Path, default=ROOT / "data/local/blind-test/f7110071.json")
    parser.add_argument("--connection", action="append", default=[])
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--reuse-cache", action="store_true")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.reuse_cache:
        with args.cache.open("rb") as stream:
            data = pickle.load(stream)
    else:
        data = extract(args.recording, args.spec, args.connection or ["page:40411.66"])
        with args.cache.open("wb") as stream:
            pickle.dump(data, stream)
    result = summarize(data)
    args.output.write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(dict(counts=result["counts"], census=result["census"],
                          clockTicks=result["clockTicks"])))


if __name__ == "__main__":
    main()
