#!/usr/bin/env python3
"""Reproduce bounded Ocean-3 Leech and native Shell-pearl collision witnesses."""

import argparse
import hashlib
import json
import math
from pathlib import Path
import statistics
import struct
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from tools.recording.analyze import decoded_frames, read_events
from tools.recording.entities import _following_header, scan_records, sparse_record
from tools.recording.protocol import DecodeError
from tools.recording.specification import load_recording_spec

BUILD = "35adb4f26da97ae97769676c24d3f4136108e638"
WITNESSES = {
    25602: ("mythic-head-rock", 8094823, 9111904),
    25637: ("mythic-head-rock-following", 8094823, 9111904),
    45426: ("body-before-crossing-crab", 10489860, 5844154),
    45451: ("body-crossing-crab", 10489860, 5844154),
    45475: ("body-after-crossing-crab", 10489860, 5844154),
    45658: ("legendary-head-rock", 13012574, 8031328),
    45706: ("legendary-head-rock-following", 13012574, 8031328),
    45693: ("bodies-of-different-leeches-cross", 8889001, 6071669),
    78558: ("body-before-crossing-shell", 6008649, 8457990),
    78622: ("body-crossing-shell", 6008649, 8457990),
    78625: ("body-after-crossing-shell", 6008649, 8457990),
    86570: ("body-flower-near-surface", 9117272, 8201947),
    87310: ("body-flower-near-surface-second", 7219359, 8201947),
    90044: ("pearl-flower-first-damage", 10655228, 8201947),
    90087: ("pearl-flower-survives-first-contact", 10655228, 8201947),
    90115: ("pearl-flower-repeated-damage", 10655228, 8201947),
    90169: ("pearl-flower-repeated-damage-second", 10655228, 8201947),
    90473: ("pearl-flower-later-contact", 10655228, 8201947),
    90490: ("pearl-before-crossing-crab", 10655228, 10159044),
    90514: ("pearl-crossing-crab", 10655228, 10159044),
    90549: ("pearl-after-crossing-crab", 10655228, 10159044),
}
FIELDS = {
    "position_x", "position_y", "radius", "angle", "health", "health_flags",
    "render_flags", "shield", "mob_descriptor", "mob_flags", "petal_descriptor",
    "petal_owner", "segment_leader", "attached_source", "projectile_type",
    "projectile_flags", "flower_flags",
}


def stamp(frame):
    return {key: frame[key] for key in ("sequence", "connection", "relativeMs")} | {
        "epoch": frame["world"]["epoch"], "tick": frame["world"]["tick"]}


def sparse_rows(frame, handles, spec):
    """Find only exact handles, with complete sparse and following-header checks."""
    data = frame["logical"][:frame["world"]["entityEndOffset"]]
    for handle in handles:
        needle = struct.pack("<I", spec.encode_u32(handle))
        offset = data.find(needle, frame["world"]["entityOffset"])
        while offset >= 0:
            try:
                row = sparse_record(data, offset, build=spec)
                if "error" not in row and row["handle"]:
                    _following_header(data, row["endOffset"], spec)
                    yield row
            except DecodeError:
                pass
            offset = data.find(needle, offset + 4)


def audit(recording, spec_path):
    spec = load_recording_spec(spec_path)
    assert spec.build_hash == BUILD, "This audit requires the Ocean-3 client spec"
    document = json.loads(spec_path.read_text())
    field_names = {str(row["id"]): name for name, row in document["entityFields"].items()}
    handles = {handle for _, a, b in WITNESSES.values() for handle in (a, b)}
    states, samples, pearl_tail = {}, [], []
    for frame in decoded_frames(read_events(recording), build=spec):
        if "world" not in frame:
            continue
        if 477322 <= frame["world"]["tick"] <= 477348:
            for row in sparse_rows(frame, {10655228}, spec):
                values = row["fields"]
                x_field = str(document["entityFields"]["position_x"]["id"])
                if x_field in values:
                    pearl_tail.append({"source": stamp(frame), "position_x": values[x_field],
                        "offset": row["offset"], "recordHex": frame["logical"][
                            row["offset"]:row["endOffset"]].hex()})
        if frame["connection"] not in (
                "page:82409.52", "page:82409.53"):
            continue
        state = states.setdefault(frame["connection"], {})
        for handle in frame["world"]["deleted"]:
            state.pop(handle, None)
        # Full geometry supplies immutable radii and descriptors; sparse fields
        # below supply both positions from the selected physical snapshot.
        for row in scan_records(frame["logical"], build=spec)[1]:
            if row["handle"] not in handles or not all(
                    key in row for key in ("x", "y", "radius")):
                continue
            values = {key: value for key, value in row.get("namedFields", {}).items()
                      if key in FIELDS}
            values.update(position_x=row["x"], position_y=row["y"], radius=row["radius"])
            state[row["handle"]] = {"values": values, "fullSource": stamp(frame),
                                    "currentFields": {}}
        current = {}
        for row in sparse_rows(frame, handles, spec):
            values = {field_names[key]: value for key, value in row["fields"].items()
                      if field_names.get(key) in FIELDS}
            entry = state.setdefault(row["handle"], {"values": {}, "fullSource": None})
            entry["values"].update(values)
            current[row["handle"]] = {"fields": values, "offset": row["offset"],
                "recordHex": frame["logical"][row["offset"]:row["endOffset"]].hex()}
        if frame["sequence"] not in WITNESSES:
            continue
        label, a, b = WITNESSES[frame["sequence"]]
        entities = []
        for handle in (a, b):
            assert handle in current, (frame["sequence"], handle, "missing exact sparse row")
            values = state[handle]["values"]
            for name in ("position_x", "position_y"):
                assert name in current[handle]["fields"], (frame["sequence"], handle, name)
            entities.append({"handle": handle, "state": dict(values),
                "fullSource": state[handle]["fullSource"], **current[handle]})
        av, bv = (row["state"] for row in entities)
        distance = math.hypot(av["position_x"] - bv["position_x"],
                              av["position_y"] - bv["position_y"])
        radii = [row.get("radius", 25 if handle == 8201947 else None)
                 for row, handle in zip((av, bv), (a, b))]
        assert all(radius is not None for radius in radii)
        samples.append({"name": label, "source": stamp(frame), "entities": entities,
            "centerDistance": distance, "sumRadii": sum(radii),
            "sameSnapshotPositions": True})
    assert len(samples) == len(WITNESSES), (len(samples), len(WITNESSES))
    with (recording / "events.ndjson").open("rb") as source:
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    pearl_tail.sort(key=lambda row: row["source"]["tick"])
    asymptote = pearl_tail[-1]["position_x"]
    fit_rows = [row for row in pearl_tail if 477323 <= row["source"]["tick"] <= 477334]
    fit = statistics.linear_regression(
        [row["source"]["tick"] - 477323 for row in fit_rows],
        [math.log(asymptote - row["position_x"]) for row in fit_rows])
    retained_per_ms = math.exp(fit.slope / 40)
    return {
        "schema": "world.ocean3-collision-audit/1", "recording": "data/local/recording/Ocean-3",
        "buildHash": BUILD, "eventsSha256": digest,
        "specSha256": hashlib.sha256(spec_path.read_bytes()).hexdigest(),
        "reproduce": "python3 tools/recording/audit/ocean3_collision.py --output docs/protocol/evidence/ocean3-collision-audit.json",
        "method": [
            "Decode with the matching generated specification, with independent codec state per socket.",
            "Read validated full records for radius/descriptor identity, and exact-handle sparse records for motion.",
            "Keep socket histories separate; both witness positions must appear in the same physical snapshot.",
            "The pearl decay fit uses directly serialized X values at distinct server ticks across five sockets; it does not carry fields across sockets or use network receive time.",
            "Store entity fragments only; omit authentication, opaque packets, player names and equipment.",
            "Flower 8201947 radius25 is the unchanged native flower radius; its extended full layout is not decoded here.",
        ],
        "observations": [
            "Free Leech heads contact wild Rocks at the sum of their transmitted radii, including r37.5 and r62.5 heads.",
            "Leech bodies pass through wild Shell and Crab centers and through bodies from another Leech family.",
            "Leech-body/flower samples remain near the summed radii, with flower HP falling during the surrounding interaction.",
            "Shell pearl10655228 survives repeated flower interactions and remains at health byte255 while the flower loses HP.",
            "Pearl10655228 also passes through a wild Crab, with a minimum witnessed distance25.958 for summed radii151.",
        ],
        "inferences": [
            "Leech head collision uses the transmitted radius, while the articulated body does not separate from unrelated wild mobs.",
            "Shell pearls are durable contact bodies, rather than projectiles consumed by their first flower contact.",
            "The pearl/flower damage window is corroborated by pearl movement and repeated flower HP loss while nearby wild mobs are outside contact reach.",
            "The pearl's free tail is consistent with the existing0.992-per-ms impulse decay.",
        ],
        "limitations": [
            "A sparse field absent from a snapshot is carried from its last validated record; it is not a new measurement.",
            "Snapshots sample motion at approximately200ms per physical socket, so a resolved contact may already have separated when observed.",
            "No independent friendly-summon, Leech-body/petal or pearl/petal collision was isolated by this bounded audit.",
            "The body/flower samples do not determine an exact reduced-knockback coefficient; the English wiki supplies that qualitative rule.",
            "The high pearl HP means unchanged quantized health cannot prove that it received zero flower body damage.",
            "Decay fit assumes the nominal40ms server tick; the exact125ms impulse displacement scale cannot be recovered without knowing the initial impulse.",
        ],
        "pearlImpulseTail": {"handle": 10655228, "nominalTickMs": 40,
            "method": "Linear regression of log(finalX-X) over ticks477323 through477334.",
            "asymptoteX": asymptote, "measuredRetainedVelocityPerTick": math.exp(fit.slope),
            "measuredRetainedVelocityPerMs": retained_per_ms,
            "existingRetainedVelocityPerMs": .992,
            "relativeError": retained_per_ms / .992 - 1, "samples": pearl_tail},
        "samples": sorted(samples, key=lambda row: row["source"]["sequence"]),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--recording", type=Path, default=ROOT / "data/local/recording/Ocean-3")
    parser.add_argument("--spec", type=Path,
        default=ROOT / f"data/local/recognize/{BUILD}.json")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    text = json.dumps(audit(args.recording, args.spec), indent=2) + "\n"
    if args.output:
        args.output.write_text(text)
    else:
        print(text, end="")


if __name__ == "__main__":
    main()
