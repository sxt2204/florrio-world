#!/usr/bin/env python3
"""Reproduce the isolated Ocean-3 Jelly impulse from checked entity records.

The case is intentionally bounded to one physical socket. Other sockets supply
only the independently decoded combat number, never interpolated coordinates.
The recording and its recognized build specification are local input artifacts.
"""

import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from tools.recording.analyze import decoded_frames, read_events
from tools.recording.entities import _following_header, full_record, sparse_record
from tools.recording.protocol import DecodeError
from tools.recording.specification import load_recording_spec

BUILD = "35adb4f26da97ae97769676c24d3f4136108e638"
CONNECTION = "page:82409.53"
VICTIM, JELLY, FLOWER, CLOCK = 4238804, 9247023, 7515037, 32776
REFERENCE = 467024
TICKS = (467014, 467019, REFERENCE, 467029, 467034, 467039)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def exact_records(frame, handles, spec):
    """Find exact handles, then require complete payload and next boundaries."""
    data = frame["logical"][:frame["world"]["entityEndOffset"]]
    for handle in handles:
        needle = struct.pack("<I", spec.encode_u32(handle))
        offset = data.find(needle, frame["world"]["entityOffset"])
        while offset >= 0:
            try:
                full = bool((data[offset + 4] ^ spec.header_xor) & spec.full_flag)
                row = (full_record(data, offset, spec) if full else
                       sparse_record(data, offset, build=spec))
                if "error" not in row and row.get("handle") == handle:
                    _following_header(data, row["endOffset"], spec)
                    yield row
            except (DecodeError, IndexError, KeyError):
                pass
            offset = data.find(needle, offset + 4)


def witness(frame, row):
    start, end = row["offset"], row["endOffset"]
    return dict(sequence=frame["sequence"], connection=frame["connection"],
                tick=frame["world"]["tick"], relativeMs=frame["relativeMs"],
                handle=row["handle"], offset=start, endOffset=end,
                fields=row.get("namedFields", {}),
                recordHex=frame["logical"][start:end].hex())


def direction(origin, target):
    vector = [target[key] - origin[key] for key in ("x", "y")]
    length = math.hypot(*vector)
    return [value / length for value in vector]


def cross(left, right):
    return left[0] * right[1] - left[1] * right[0]


def audit(recording, spec_path):
    spec = load_recording_spec(spec_path)
    if spec.build_hash != BUILD:
        raise ValueError(f"This bounded audit requires build {BUILD}")
    state, identity, points, records, commands = {}, {}, {}, [], []
    for frame in decoded_frames(read_events(recording), build=spec):
        if "world" not in frame:
            continue
        tick = frame["world"]["tick"]
        if REFERENCE <= tick <= 467034:
            for command in frame.get("worldCommands", {}).get("records", []):
                values = command.get("values", [])
                if (command.get("commandName") == "combat_number" and
                        len(values) == 3 and values[:2] == [VICTIM, 0]):
                    commands.append(dict(sequence=frame["sequence"],
                        connection=frame["connection"], tick=tick, command=command))
        if frame["connection"] != CONNECTION:
            continue
        if tick > TICKS[-1]:
            break
        for row in exact_records(frame, (VICTIM, JELLY, FLOWER, CLOCK), spec):
            handle = row["handle"]
            value = state.setdefault(handle, {})
            value.update(row.get("namedFields", {}))
            for source, target in (("position_x", "x"), ("position_y", "y")):
                if source in row.get("namedFields", {}):
                    value[target] = row["namedFields"][source]
            for key in ("x", "y", "radius", "mob", "petal"):
                if key in row:
                    value[key] = row[key]
            if handle in (VICTIM, JELLY) and ("mob" in row or "petal" in row):
                identity.setdefault(handle, witness(frame, row) | {
                    key: row[key] for key in ("radius", "mob", "petal") if key in row})
            if tick in TICKS:
                records.append(witness(frame, row))
        if tick in TICKS:
            points[tick] = dict(tick=tick, sequence=frame["sequence"],
                relativeMs=frame["relativeMs"],
                clock=state[CLOCK]["monotonic_milliseconds"],
                entities={str(handle): {key: state[handle][key]
                    for key in ("x", "y", "health", "radius") if key in state[handle]}
                    for handle in (VICTIM, JELLY, FLOWER)})
    if set(points) != set(TICKS) or set(identity) != {VICTIM, JELLY} or not commands:
        raise ValueError("The expected Ocean-3 identity, clock, or impact witnesses are missing")
    if (identity[VICTIM]["mob"]["type"] != 31 or
            identity[VICTIM]["mob"]["rarity"] != 4 or
            identity[JELLY]["petal"]["type"] != 34 or
            identity[JELLY]["petal"]["rarity"] != 5):
        raise ValueError("The isolated case no longer matches its reviewed descriptors")
    reference = points[REFERENCE]
    victim, petal, flower = (reference["entities"][str(handle)]
                              for handle in (VICTIM, JELLY, FLOWER))
    owner_direction = direction(flower, victim)
    petal_direction = direction(petal, victim)
    fits = []
    for tick in TICKS[3:]:
        sample = points[tick]
        milliseconds = sample["clock"] - reference["clock"]
        retention = .992 ** milliseconds
        velocity = [(sample["entities"][str(VICTIM)][axis] - victim[axis]) /
                    (.125 * (1 - retention)) for axis in ("x", "y")]
        ordinary = cross(velocity, owner_direction) / cross(petal_direction, owner_direction)
        jelly = cross(petal_direction, velocity) / cross(petal_direction, owner_direction)
        fits.append(dict(tick=tick, sequence=sample["sequence"],
            deltaMilliseconds=milliseconds, measuredPostImpactVelocity=velocity,
            ordinaryCollisionImpulse=ordinary, jellyImpulse=jelly,
            perExchangeScale=jelly * victim["radius"] ** 2 / (7500 * 2)))
    damage = commands[0]["command"]["values"][2]
    single_exchange_damage = 2430 - 65
    # Three exchanges require starting HP > 2*2025. Even before clamping each
    # armor-reduced hit to zero, their total exceeds
    # 2430*(1 + .5 + 0) - 3*65 = 3450. Clamping only raises this lower bound;
    # larger exchange counts also have larger lower bounds.
    three_exchange_damage_lower_bound = 3 * (2430 / 2 - 65)
    if not single_exchange_damage < damage < three_exchange_damage_lower_bound:
        raise ValueError("The recorded damage does not isolate two durability exchanges")
    approximate_damage = (2430 - 65) + (2430 * (1 - 2025 / (2430 * 1.35)) - 65)
    inferred_health = 2430 * 2025 / (2 * (2430 - 65) - damage)
    return dict(schema="world.ocean3-jelly-knockback/1", buildHash=BUILD,
        recording=str(recording), eventsSha256=digest(recording / "events.ndjson"),
        specSha256=digest(spec_path), connection=CONNECTION,
        nativeStatSources=["reference/52618cae/exports/petals.jsonl:34",
                           "reference/52618cae/exports/mobs.jsonl:31",
                           "reference/wiki/en/petals/Jelly.md"],
        tooltip=dict(rarity="mythic", knockback=7500, damage=2430, health=2430),
        victim=dict(handle=VICTIM, type=31, sid="jellyfish", rarity=4,
                    radius=150, armor=65, lightningContactDamage=2025),
        source=dict(handle=JELLY, ownerFlower=FLOWER),
        exchangeInference=dict(count=2, recordedCombatNumber=damage,
            singleExchangeDamage=single_exchange_damage,
            threeExchangeDamageLowerBound=three_exchange_damage_lower_bound,
            countReason="A full-health first exchange deals 2365; three or more exchanges "
                "deal more than 3450 because the petal must survive two 2025-damage "
                "retaliations. The recorded total lies strictly between these bounds.",
            approximateHealthMultiplier=1.35,
            approximateDamageFormula="(2430-65)+(2430*(1-2025/(2430*1.35))-65)",
            approximatePredictedDamage=approximate_damage,
            recordedMinusApproximateDamage=damage - approximate_damage,
            inferredEffectivePetalHealth=inferred_health,
            inferredEffectiveHealthMultiplier=inferred_health / 2430,
            effectiveHealthInterpretation="The effective health values solve the two-hit "
                "damage equation algebraically. They do not establish an actual talent "
                "multiplier or explain the remaining damage-model discrepancy."),
        directions=dict(awayFromOwner=owner_direction, awayFromPetal=petal_direction),
        fits=fits, identity=list(identity.values()),
        points=[points[tick] for tick in TICKS], records=records, combatNumbers=commands,
        adoptedRule="For every live durability exchange: velocity += "
            "normalize(target - ownerFlower) * tooltipKnockback * 500 / targetRadiusSquared. "
            "Velocity is in units/second. Add the ordinary petal collision response separately.",
        limitations=[
            "The isolated impulse uses Mythic Jelly against Legendary Jellyfish; other rarity "
            "tooltip values come from the independently exported client catalog.",
            "Two exchanges are inferred under the native 2430 damage/2025 retaliation/65 "
            "armor and current-health damage scaling model. A 1.35 health multiplier "
            "predicts 3230, which is 0.529296875 below the recorded 3230.529296875. "
            "This is an approximate match, not an exact one; the discrepancy is unresolved.",
            "The algebraically inferred effective health multiplier is about 1.3504765. "
            "It is not an independently decoded talent value or evidence that floating-point "
            "rounding explains the discrepancy.",
            "Coordinate/clock fits use only physical socket .53. Other sockets only supply "
            "the verified combat number; they are not treated as duplicate snapshots.",
            "Binary32 coordinate rounding leaves fitted scales 500.07..500.25 around 500.",
            "Known-handle scans are boundary checked, but are not a complete world replay."])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--recording", type=Path,
                        default=ROOT / "data/local/recording/Ocean-3")
    parser.add_argument("--spec", type=Path,
                        default=ROOT / "data/local/recognize" / f"{BUILD}.json")
    parser.add_argument("--output", type=Path,
                        default=ROOT / "docs/protocol/evidence/ocean3-jelly-audit.json")
    args = parser.parse_args()
    result = audit(args.recording, args.spec)
    result["recording"] = "data/local/recording/Ocean-3"
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(dict(output=str(args.output),
        perExchangeScales=[fit["perExchangeScale"] for fit in result["fits"]],
        recordedDamage=result["exchangeInference"]["recordedCombatNumber"]), indent=2))


if __name__ == "__main__":
    main()
