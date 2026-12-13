"""Measure Wasp/Mantis from boundary-checked, sanitized entity observations.

Input is the NDJSON produced by the shared recording audit exporter. Field names
come from the recording's Wasm specification; no sparse field number is assumed.
Physical connections, epochs and complete handles remain independent.
"""

import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
import json
import math
from pathlib import Path
import pickle


MOBS = {44: "mantis", 56: "wasp"}
TAU = math.tau


def distribution(values):
    values = sorted(value for value in values if math.isfinite(value))
    if not values:
        return {"samples": 0}
    return dict(samples=len(values), minimum=values[0], maximum=values[-1],
                percentiles={str(p): values[int((len(values)-1)*p/100)]
                             for p in (10, 25, 50, 75, 90, 99)})


def extract(path):
    meta, tracks, clocks, updates, players = {}, {}, {}, defaultdict(list), set()
    for line in path.open():
        row = json.loads(line)
        group = row.get("group", row["connection"]), row["epoch"]
        key = group + (row["handle"],)
        n = dict(row.get("namedFields", {}))
        if "monotonic_milliseconds" in n:
            clocks[group + (row["tick"],)] = n["monotonic_milliseconds"] / 1000
        if "equipment" in n:
            players.add(key)
        if n.get("view_follow"):
            players.add(group + (n["view_follow"],))
        # The December 4 full reader predates named full fields.
        if "componentMask" in row and "fields" not in row:
            for old, name in (("x", "x"), ("y", "y"), ("radius", "radius"),
                              ("angle", "angle"), ("mobState", "mob_state"),
                              ("petalOwner", "petal_owner"),
                              ("attachedSource", "attached_source")):
                if old in row:
                    n[name] = row[old]
            if "healthBytes" in row:
                n["health"] = row["healthBytes"][0]
            if "projectile" in row:
                n["projectile_type"] = row["projectile"]["type"]
        mob = row.get("mob", {})
        if mob.get("type") in MOBS or n.get("projectile_type") in (6, 7):
            if key not in meta:
                meta[key] = {name: row[name] for name in (
                    "sequence", "tick", "relativeMs", "connection", "epoch", "buildHash",
                    "offset", "endOffset", "boundary", "mob") if name in row}
                meta[key]["projectile"] = n.get("projectile_type", 0)
        if key not in meta and key not in players:
            continue
        if "position_x" in n:
            n["x"] = n["position_x"]
        if "position_y" in n:
            n["y"] = n["position_y"]
        fields = {k: v for k,v in n.items() if k in (
            "x", "y", "angle", "health", "mob_state", "radius", "attached_source", "petal_owner")}
        updates[key].append(dict(fields=fields, tick=row["tick"], sequence=row["sequence"],
            offset=row["offset"], relativeMs=row.get("relativeMs"),
            full="componentMask" in row and "fields" not in row,
            explicit="x" in n or "y" in n, angleExplicit="angle" in n,
            attachExplicit="attached_source" in n))
    # Socket arrival may be reordered; a later sequence for the same tick is
    # retained only within that exact physical connection/epoch/handle.
    for key, rows in updates.items():
        state = dict(x=math.nan, y=math.nan, angle=0, health=255,
            mob_state=0, radius=0, attached_source=0, petal_owner=0, full=-1)
        result = {}
        for row in sorted(rows, key=lambda r: (r["tick"], r["sequence"])):
            state.update(row.pop("fields"))
            if row.pop("full"):
                state["full"] = row["tick"]
            if math.isfinite(state["x"]+state["y"]):
                result[row["tick"]] = dict(state, **row)
        tracks[key] = list(result.values())
    return dict(meta=meta, tracks=dict(tracks), clocks=clocks, players=players)


def reference(data, key, row):
    return dict(connection=key[0], epoch=key[1], handle=key[2],
                **{name: row[name] for name in ("tick", "sequence", "offset", "relativeMs")},
                serverSeconds=data["clocks"].get(key[:2]+(row["tick"],)))


def velocity_rows(data, key):
    previous = None
    for row in data["tracks"].get(key, ()):
        if previous:
            t0 = data["clocks"].get(key[:2]+(previous["tick"],))
            t1 = data["clocks"].get(key[:2]+(row["tick"],))
            dt = t1-t0 if t0 is not None and t1 is not None else 0
            if .004 <= dt <= .2 and row["explicit"] and previous["explicit"]:
                dx, dy = row["x"]-previous["x"], row["y"]-previous["y"]
                yield dict(row, dt=dt, vx=dx/dt, vy=dy/dt,
                           speed=math.hypot(dx, dy)/dt)
        previous = row


def analyze(data):
    speeds, launches, release_intervals = defaultdict(list), defaultdict(list), defaultdict(list)
    stable, stable_examples, launch_examples = defaultdict(list), defaultdict(list), []
    census = Counter()
    for key, meta in data["meta"].items():
        mob = meta.get("mob", {})
        if mob.get("type") in MOBS:
            kind, rarity = mob["type"], mob["rarity"]
            census[kind, rarity] += 1
            velocities = list(velocity_rows(data, key))
            for i, row in enumerate(velocities):
                group = kind, rarity, row["mob_state"]
                if row["health"] > 0:
                    speeds[group].append(row["speed"])
                window = velocities[max(0, i-5):i+1]
                if (len(window) == 6 and window[-1]["tick"]-window[0]["tick"] <= 30
                        and len({(r["health"], r["mob_state"], r["full"]) for r in window}) == 1
                        and min(r["speed"] for r in window) > 20
                        and max(r["speed"] for r in window)/min(r["speed"] for r in window) < 1.02):
                    stable[group].append(row["speed"])
                    if len(stable_examples[group]) < 3:
                        stable_examples[group].append(reference(data, key, row))
        if meta["projectile"] != 7:
            continue
        rows = data["tracks"].get(key, ())
        for previous, row in zip(rows, rows[1:]):
            if (previous["attached_source"] and row["attached_source"] == 0
                    and row["attachExplicit"]):
                source = key[:2]+(previous["attached_source"],)
                source_meta = data["meta"].get(source, {}).get("mob", {})
                if source_meta.get("type") != 56:
                    continue
                item = reference(data, key, row) | dict(source=source[2], rarity=source_meta["rarity"])
                if item["serverSeconds"] is not None:
                    launches[source].append(item)
                    if len(launch_examples) < 12:
                        launch_examples.append(item)
    for source, items in launches.items():
        items.sort(key=lambda r: r["tick"])
        for a, b in zip(items, items[1:]):
            release_intervals[a["rarity"]].append(b["serverSeconds"]-a["serverSeconds"])
    return dict(schema="world.jungle-shooters-audit/1", clockTicks=len(data["clocks"]),
        census=[dict(mob=MOBS[k], rarity=r, physicalSocketHandles=v) for (k,r),v in sorted(census.items())],
        stableSpeeds=[dict(mob=MOBS[k], rarity=r, state=s, **distribution(v),
                          examples=stable_examples[k,r,s]) for (k,r,s),v in sorted(stable.items())],
        waspReleaseIntervals=[dict(rarity=r, **distribution(v)) for r,v in sorted(release_intervals.items())],
        waspReleaseExamples=launch_examples,
        limitations=["Boundary-checked candidate observations are not a complete replay.",
            "Connections remain independent; duplicate socket observations are not independent trials.",
            "Stable movement is selected over six explicit position intervals with <2% speed spread; it may still include slow effects.",
            "All times use the Wasm-named server monotonic clock, never capture/arrival intervals.",
            "First visibility is not a birth; release requires an observed attached-source clear."])


def missile_fixture(data):
    # This complete generation-bearing handle is the newly mounted Unusual
    # Wasp missile in Jungle-2. Five connections publish different tick residues;
    # every point keeps its original physical connection and source offset.
    handle, source, epoch = 11189934, 13877324, 1
    rows, previous_clocks = {}, {}
    for key, history in data["tracks"].items():
        if key[1:] != (epoch, handle):
            continue
        for row in history:
            clock = data["clocks"].get(key[:2] + (row["tick"],))
            if clock is None or row["tick"] > 991166:
                continue
            if row["petal_owner"] != source:
                raise ValueError("fixture owner handle changed")
            point = dict(reference(data, key, row),
                position=[row["x"], row["y"]], angleU16=row["angle"],
                attachedSource=row["attached_source"], radius=row["radius"])
            if row["tick"] in rows and rows[row["tick"]]["position"] != point["position"]:
                raise ValueError("conflicting transforms on a shared server tick")
            rows[row["tick"]] = point
        for key_clock, value in data["clocks"].items():
            if key_clock[:2] == key[:2] and key_clock[2] == 991155:
                previous_clocks[key_clock[2]] = value
    ordered = [rows[tick] for tick in sorted(rows)]
    birth = ordered[0]
    free = [row for row in ordered if row["attachedSource"] == 0]
    if birth["tick"] != 991119 or birth["position"] != [-24.0, 0.0] or len(free) != 11:
        raise ValueError("expected new abdomen-mounted birth and eleven release samples")
    return dict(schema="recording.jungle-wasp-flight/1", recording="Jungle-2",
        buildHash="ecbdece7e3bb3115707365a1ca941ac2111d620c",
        handle=handle, sourceHandle=source, bodyRadius=36,
        birth=birth, previousReleaseClock=previous_clocks[991155], samples=free,
        limitations=["Tick residues are interleaved only for this same generation-bearing missile.",
            "The mounted birth has the short abdomen offset; later attached transforms extend it.",
            "The fixture stops before the observed health loss at tick 991167.",
            "Transform quantization and update phase leave a small trajectory fit residual."])


def locking_fixture(data):
    # Explicit generation handles selected from bounded approach/escape
    # windows. Do not turn arbitrary state edges into targets.
    windows = (
        (23240709, 12534196, 990529),   # Jungle-2 Common Mantis acquires
        (23240709, 12534196, 990781),   # the same Mantis loses the flower
        (23869713, 12534196, 992736),   # Common Wasp acquires
        (24316012, 12534196, 992844),   # Unusual Wasp acquires
        (19934565, 25561045, 1016878),  # Rare Wasp acquires
        (22688384, 25561045, 1017886),  # Epic Mantis acquires
        (20292956, 25561045, 1028258),  # Epic Wasp acquires
        (16856486, 11943663, 998585),   # Unusual Mantis acquires
        (16856486, 11943663, 998665),   # Unusual Mantis loses
        (22907381, 11943663, 997306),   # Common Wasp acquires
        (22907381, 11943663, 997378),   # Common Wasp loses
        (10501674, 11943663, 997442),   # another Common Wasp loses
        (14651014, 11943663, 997494),   # Unusual Wasp loses
        (6558669, 6621125, 546428),     # Jungle Epic Mantis approach
        (7539670, 6621125, 550702),     # Jungle Legendary Wasp approach
    )
    cases = []
    for mob_handle, flower_handle, tick in windows:
        observations = {}
        metadata = None
        for key, meta in data["meta"].items():
            if key[1:] != (1, mob_handle):
                continue
            metadata = meta
            flowers = {row["tick"]: row for row in
                       data["tracks"].get(key[:2] + (flower_handle,), ())}
            for row in data["tracks"].get(key, ()):
                if row["tick"] not in (tick-1, tick) or row["tick"] not in flowers:
                    continue
                flower = flowers[row["tick"]]
                item = dict(
                    mob=reference(data, key, row) | dict(
                        position=[row["x"], row["y"]], radius=row["radius"],
                        health=row["health"], state=row["mob_state"], angleU16=row["angle"],
                        lastFullTick=row["full"]),
                    flower=reference(data, key[:2] + (flower_handle,), flower) | dict(
                        position=[flower["x"], flower["y"]], health=flower["health"]),
                    distance=math.hypot(row["x"]-flower["x"], row["y"]-flower["y"]))
                old = observations.get(row["tick"])
                if old and any(old["mob"][name] != item["mob"][name]
                               for name in ("position", "radius", "state", "health")):
                    raise ValueError("conflicting shooter transforms at a selected shared tick")
                if old and old["flower"]["position"] != item["flower"]["position"]:
                    raise ValueError("conflicting flower transforms at a selected shared tick")
                observations[row["tick"]] = item
        if not observations:
            continue
        if set(observations) != {tick-1, tick}:
            raise ValueError(f"missing adjacent ticks for selected shooter {mob_handle}/{tick}")
        before, after = observations[tick-1], observations[tick]
        if before["mob"]["state"] == after["mob"]["state"]:
            raise ValueError(f"selected shooter {mob_handle}/{tick} has no state edge")
        if before["mob"]["health"] != 255 or after["mob"]["health"] != 255:
            raise ValueError("selected acquisition/escape witness contains health loss")
        cases.append(dict(mob=MOBS[metadata["mob"]["type"]],
            rarity=metadata["mob"]["rarity"], buildHash=metadata["buildHash"],
            transition="acquire" if after["mob"]["state"] == 1 else "disengage",
            before=before, after=after))
    return dict(schema="recording.jungle-shooter-locks/1", cases=cases,
        reconstruction=dict(mantisAcquireRadius="16 * bodyRadius + targetRadius",
            waspAcquireRadius="21 * bodyRadius + targetRadius", retentionScale=1.5,
            outsideRetentionGraceSeconds=0),
        limitations=[
            "Only the selected generation handles interleave physical-socket tick residues; each point retains its original connection/sequence/offset.",
            "Same-tick conflicts are rejected; no global merging of entity timelines is performed.",
            "The flower is a position/facing-matched candidate, not an exposed native AI-target field; unseen allies and remote provocation remain possible.",
            "Adjacent published states constrain the transition but not its exact internal update order or threshold.",
            "Radius coefficients and 1.5 retention are rounded reconstruction fits; target radius25 and extrapolation beyond observed rarities are assumptions."])


def pea_fixture(data):
    source, flower, epoch = 23240709, 12534196, 1
    handles = (24216780, 23961932, 19341274, 23901880, 22197858, 25431444)

    def selected(handle, projectile=False):
        result = {}
        for key, history in data["tracks"].items():
            if key[1:] != (epoch, handle):
                continue
            if projectile and data["meta"].get(key, {}).get("projectile") != 6:
                raise ValueError("expected a native type-6 pea")
            for row in history:
                if data["clocks"].get(key[:2] + (row["tick"],)) is None:
                    continue
                if projectile and (row["petal_owner"] != source or row["attached_source"]):
                    raise ValueError("pea source changed or a selected pea became attached")
                point = reference(data, key, row) | dict(position=[row["x"], row["y"]],
                    angleU16=row["angle"], health=row["health"], radius=row["radius"],
                    lastFullTick=row["full"])
                old = result.get(row["tick"])
                if old and any(old[name] != point[name] for name in (
                        "position", "angleU16", "health", "radius")):
                    raise ValueError("conflicting selected pea/source transform")
                result[row["tick"]] = point
        return result

    source_rows, flower_rows = selected(source), selected(flower)
    flights, maximum_error = [], 0
    for handle in handles:
        rows = selected(handle, True)
        birth = min(rows)
        samples = [rows[tick] for tick in range(birth, birth+12)]
        previous = source_rows[birth-1]
        if any(row["health"] != 255 for row in samples):
            raise ValueError("selected early pea flight contains health loss")
        heading = samples[0]["angleU16"] * TAU / 65536
        direction = math.cos(heading), math.sin(heading)
        position, boost, time = list(previous["position"]), 1400, previous["serverSeconds"]
        first_error = None
        for row in samples:
            dt = row["serverSeconds"]-time
            if not .004 <= dt <= .05:
                raise ValueError("selected pea flight does not have native adjacent ticks")
            decay = .992 ** (dt*1000)
            travel = 600*dt + boost*.125*(1-decay)
            position = [position[i]+direction[i]*travel for i in (0, 1)]
            boost *= decay
            error = math.dist(position, row["position"])
            if first_error is None:
                first_error = error
            maximum_error = max(maximum_error, error)
            time = row["serverSeconds"]
        if first_error > .01:
            raise ValueError("selected pea first point does not resolve a native launch step")
        first = samples[0]
        key = first["connection"], first["epoch"], first["handle"]
        if first["lastFullTick"] != birth:
            raise ValueError("selected launch does not begin with a full transform")
        flights.append(dict(handle=handle, birthBoundary=data["meta"][key],
            firstPointPositionError=first_error, sourcePrevious=previous,
            flowerAtLaunch=flower_rows[birth], sourceAtLaunch=source_rows[birth],
            publishedLaunchDistance=math.dist(source_rows[birth]["position"],
                                              flower_rows[birth]["position"]),
            samples=samples))
    if maximum_error > .1:
        raise ValueError(f"pea native-step fit exceeded quantization bound: {maximum_error}")
    return dict(schema="recording.jungle-mantis-flight/1", recording="Jungle-2",
        buildHash="ecbdece7e3bb3115707365a1ca941ac2111d620c",
        sourceHandle=source, flowerHandle=flower, flights=flights,
        reconstruction=dict(launchSpeed=2000, cruiseSpeed=600,
            boostRetentionPerMillisecond=.992, boostTravelKernelSeconds=.125,
            origin="previous native tick source centre", maximumPositionError=maximum_error),
        limitations=[
            "Only these complete generation handles interleave same-build physical-socket tick residues; every point retains its raw reference and conflicts are rejected.",
            "Earliest visibility alone is not birth evidence: these first points additionally fit previous source centre plus one native launch step within0.01 units.",
            "Six short flights from one Common Mantis constrain the kernel; high-rarity launch physics is an extrapolation.",
            "A third pea is published near971 source/flower distance after commitment; it cannot identify a new burst's exact firing-range boundary.",
            "The selected flower is a position/facing-matched candidate, not an exposed native AI-target field."])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--entities", type=Path)
    parser.add_argument("--cache", type=Path)
    parser.add_argument("--reuse-cache", action="store_true")
    parser.add_argument("--missile-fixture", type=Path)
    parser.add_argument("--lock-fixture", type=Path)
    parser.add_argument("--pea-fixture", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.reuse_cache:
        with args.cache.open("rb") as stream:
            data = pickle.load(stream)
    else:
        data = extract(args.entities)
        if args.cache:
            with args.cache.open("wb") as stream:
                pickle.dump(data, stream)
    result = analyze(data)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2)+"\n")
    if args.missile_fixture:
        args.missile_fixture.write_text(json.dumps(missile_fixture(data), indent=2)+"\n")
    if args.lock_fixture:
        args.lock_fixture.write_text(json.dumps(locking_fixture(data), indent=2)+"\n")
    if args.pea_fixture:
        args.pea_fixture.write_text(json.dumps(pea_fixture(data), indent=2)+"\n")
    print(f"Wrote {args.output}")


if __name__ == "__main__":
    main()
