"""Glass's per-target attraction cooldown, with and without Lentil.

Input is the sanitized jungle_dec12 exporter output using the original
6aaea4bf Wasm specification. Only explicitly selected generation handles in
the five sockets of this one world are interleaved; every endpoint retains
its physical socket and byte offsets. No authentication data is exported.
"""

import argparse
from collections import defaultdict
import json
import math
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.recording.audit.sewers_attraction import spring
from tools.recording.audit.sewers_physics import invert, point

BUILD = "6aaea4bfa7a614e676b08375af63f3e97ea9955c"
OWNER = 3483119
TARGET = 34303
SOCKETS = {f"page:62643.{i}" for i in range(57, 62)}
CASES = (
    ("three-mythic-lentils-hit-return-reacquire", 3572065, 383870, 383902, 3),
    ("no-lentil-hit-return", 3343349, 385190, 385221, 0),
)


def reference(row, clocks):
    return {key: row[key] for key in (
        "tick", "sequence", "connection", "offset", "endOffset", "relativeMs")
    } | dict(position=point(row), serverTimeMs=clocks[row["tick"]])


def extract(path):
    identities = {}
    for line in path.open():
        row = json.loads(line)
        if row["connection"] not in SOCKETS or row["epoch"] != 1:
            continue
        fields = row.get("namedFields", {})
        petal = row.get("petal", {})
        if not (petal.get("type") == 79 and fields.get("petal_owner") == OWNER or
                row.get("mob", {}).get("type") == 57 and row["handle"] == TARGET):
            continue
        identity = {key: row.get(key, fields.get(key)) for key in (
            "petal", "mob", "radius", "petal_owner") if key in row or key in fields}
        old = identities.get(row["handle"])
        if old and old["identity"] != identity:
            raise ValueError("Conflicting full entity identity")
        identities.setdefault(row["handle"], dict(identity=identity, source=row))

    state, history, clocks = {}, defaultdict(dict), {}
    for line in path.open():
        row = json.loads(line)
        if row["connection"] not in SOCKETS or row["epoch"] != 1:
            continue
        if row["buildHash"] != BUILD:
            raise ValueError("Glass audit requires its selected original Wasm build")
        fields = dict(row.get("namedFields", {}))
        tick, handle = row["tick"], row["handle"]
        if "monotonic_milliseconds" in fields:
            clock = fields["monotonic_milliseconds"]
            if tick in clocks and abs(clocks[tick] - clock) > .00001:
                raise ValueError("Conflicting clocks on interleaved tick")
            clocks[tick] = clock
        if handle not in identities and handle != OWNER:
            continue
        # Seed only validated immutable identity, never another socket's
        # coordinates, input flags or carried dynamic state.
        current = state.setdefault((row["connection"], handle),
                                   dict(identities.get(handle, {}).get("identity", {})))
        for source, target in (("position_x", "x"), ("position_y", "y")):
            if source in fields:
                fields[target] = fields.pop(source)
        current.update(fields)
        if not all(key in current for key in ("x", "y")):
            continue
        if handle != OWNER and not ("x" in fields or "y" in fields):
            continue
        sample = dict(current, **{key: row[key] for key in (
            "tick", "sequence", "connection", "offset", "endOffset", "relativeMs")})
        old = history[handle].get(tick)
        if old and point(old) != point(sample):
            raise ValueError("Conflicting positions on interleaved entity tick")
        history[handle][tick] = sample
    return history, clocks, identities


def triplet(history, clocks, handle, tick):
    track = history[handle]
    if not all(t in track and t in clocks for t in range(tick - 1, tick + 2)):
        return None
    if tick not in history[OWNER]:
        return None
    dt0, dt1 = clocks[tick] - clocks[tick - 1], clocks[tick + 1] - clocks[tick]
    if not (5 < dt0 < 60 and 5 < dt1 < 60):
        return None
    owner = history[OWNER][tick]
    flags = owner.get("flower_flags", 0) & 3
    radius = 40 if flags & 2 else 280 if flags & 1 else 65
    velocity, acceleration, _, target = invert(track[tick - 1], track[tick],
                                               track[tick + 1], dt0, dt1)
    return dict(radius=radius, actions=flags, velocity=velocity,
                acceleration=acceleration, target=target)


def advance(position, velocity, target, milliseconds):
    force, damping = spring(position, target), .992 ** milliseconds
    pre = [velocity[k] + force[k] * milliseconds for k in range(2)]
    return ([position[k] + pre[k] * 125 * (1 - damping) for k in range(2)],
            [value * damping for value in pre])


def replay_case(spec, history, clocks, identities):
    name, handle, start, end, lentils = spec
    track, owners = history[handle], history[OWNER]
    first = triplet(history, clocks, handle, start)
    if first is None:
        raise ValueError("Missing initial Glass triplet")
    radius, angular_speed = first["radius"], 2.5
    anchors = []
    for tick in range(start - 70, end + 71):
        if start - 2 <= tick <= end + 2:
            continue
        row = triplet(history, clocks, handle, tick)
        if not row or row["radius"] != radius or row["target"] is None:
            continue
        center, target = point(owners[tick]), row["target"]
        if abs(math.dist(center, target) - radius) >= .04:
            continue
        theta = math.atan2(target[1] - center[1], target[0] - center[0])
        anchors.append(dict(tick=tick, phase=theta - angular_speed * clocks[tick + 1] / 1000))
    if len(anchors) < 4:
        raise ValueError("Insufficient independent free-orbit phase anchors")
    phase = math.atan2(sum(math.sin(a["phase"]) for a in anchors),
                       sum(math.cos(a["phase"]) for a in anchors))
    spread = max(abs((a["phase"] - phase + math.pi) % math.tau - math.pi) for a in anchors)
    if spread >= .0005:
        raise ValueError("Unstable independent orbit phase")
    target = identities[TARGET]["source"]
    target_point, target_radius = point(target), target["radius"]
    position, velocity = list(point(track[start])), first["velocity"].copy()
    old_position, old_velocity = position.copy(), velocity.copy()
    max_error = old_error = 0
    samples = []
    old_hold_until = 0
    for tick in range(start, end + 1):
        if tick not in track or tick not in owners or tick not in clocks:
            raise ValueError("Missing selected raw Glass/owner endpoint")
        sample = reference(track[tick], clocks) | dict(ownerPoint=point(owners[tick]))
        if tick < end:
            row = triplet(history, clocks, handle, tick)
            if row is None or row["radius"] != radius or row["actions"] != first["actions"]:
                raise ValueError("Incomplete or changing-stance Glass fixture")
            angle = phase + angular_speed * clocks[tick + 1] / 1000
            orbit = [sample["ownerPoint"][k] + radius * f(angle)
                     for k, f in enumerate((math.cos, math.sin))]
            candidates = {"free": orbit, "mob": target_point}
            residuals = {mode: math.dist(spring(point(track[tick]), destination),
                                         row["acceleration"])
                         for mode, destination in candidates.items()}
            mode = min(residuals, key=residuals.get)
            if residuals[mode] >= .00003 or max(residuals.values()) <= 3 * residuals[mode]:
                raise ValueError("Ambiguous Glass force in selected fixture")
            dt = clocks[tick + 1] - clocks[tick]
            position, velocity = advance(position, velocity, candidates[mode], dt)
            max_error = max(max_error, math.dist(position, point(track[tick + 1])))
            eligible = math.dist(orbit, target_point) - target_radius < 27 * math.sqrt(radius / 40) + lentils * 48
            if eligible:
                old_hold_until = clocks[tick + 1] + 200
            old_destination = target_point if eligible or clocks[tick + 1] < old_hold_until else orbit
            old_position, old_velocity = advance(old_position, old_velocity, old_destination, dt)
            old_error = max(old_error, math.dist(old_position, point(track[tick + 1])))
            sample.update(expectedMode=mode, actions=row["actions"],
                orbitTarget=orbit, orbitEdge=math.dist(orbit, target_point) - target_radius,
                targetGap=math.dist(point(track[tick]), target_point) - target_radius - track[tick]["radius"],
                forceResidual=residuals[mode], alternativeForceResidual=max(residuals.values()))
        samples.append(sample)
    return dict(name=name, handle=handle, petalType=79, rarity=0,
        petalRadius=identities[handle]["identity"]["radius"], lentilCount=lentils,
        lentilBonus=lentils * 48, orbitRadius=radius, angularSpeed=angular_speed,
        initialPhase=(phase + angular_speed * clocks[start] / 1000) % math.tau,
        initialVelocity=first["velocity"], precedingEndpoint=reference(track[start - 1], clocks),
        targetHandle=TARGET, targetRadius=target_radius, targetPosition=target_point,
        targetSource=reference(target, clocks), phaseAnchorTicks=[a["tick"] for a in anchors],
        phaseSpread=spread, maximumReplayPositionError=max_error,
        oldContinuousAttractionPositionError=old_error, samples=samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--entities", type=Path, required=True)
    parser.add_argument("--wire-report", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--fixture", type=Path, required=True)
    args = parser.parse_args()
    wire = json.loads(args.wire_report.read_text())
    if wire["buildHash"] != BUILD:
        raise ValueError("Unexpected wire report build")
    history, clocks, identities = extract(args.entities)
    cases = [replay_case(case, history, clocks, identities) for case in CASES]
    limitations = [
        "Bounded boundary-checked decoding, not a complete world replay; wire stops remain listed.",
        "Only these generation handles in epoch1 and five selected sockets are interleaved; dynamic state stays socket-local.",
        "Every interleaved tick is checked for conflicting clocks and positions.",
        "Motion modes are inferred from raw endpoint acceleration, not exposed server AI state.",
        "Phase is fitted from free-orbit anchors outside each complete fixture interval.",
        "Lentil count is corroborated by footage and equipment slots7/8/9 clearing at384539/384555/384566.",
        "One-second per-target damage cooldown is established separately; these cases identify its attraction effect.",
        "Multi-target priority and other mob/projectile interactions are not identified by these cases.",
    ]
    common = dict(recording="Glass", buildHash=BUILD, eventsSha256=wire["eventsSha256"],
                  ownerHandle=OWNER, epoch=1, limitations=limitations)
    fixture = dict(schema="recording.glass-attraction-motion/1", **common,
                   units=dict(position="world units", time="milliseconds", velocity="world units/ms"),
                   cases=cases)
    report = dict(schema="world.glass-motion-audit/1", **common,
        decoderDiagnostics=wire["diagnostics"], entityStops=wire["entityStops"],
        positionConflicts=0, clockConflicts=0,
        cases=[{key: value for key, value in case.items() if key not in ("samples", "phaseAnchorTicks")}
               | dict(tickRange=[case["samples"][0]["tick"], case["samples"][-1]["tick"]],
                      forceModes=dict((mode, sum(row.get("expectedMode") == mode for row in case["samples"]))
                                      for mode in ("free", "mob"))) for case in cases])
    args.fixture.write_text(json.dumps(fixture, indent=2) + "\n")
    args.output.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps({case["name"]: dict(error=case["maximumReplayPositionError"],
          oldError=case["oldContinuousAttractionPositionError"]) for case in cases}, indent=2))


if __name__ == "__main__":
    main()
