#!/usr/bin/env python3
"""Recheck bounded Ocean-2 Starfish witnesses against their native records."""

import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.recording.analyze import read_events
from tools.recording.audit.support import dec04_frames
from tools.recording.entities import _following_header, full_record, sparse_record
from tools.recording.protocol import DecodeError
from tools.recording.versions import DEC04


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def clock_record(frame):
    data = frame["logical"][:frame["world"]["entityEndOffset"]]
    # The clock is the leading world entity. Walk only established boundaries.
    offset = frame["world"]["entityOffset"]
    while offset + 5 <= len(data):
        try:
            row = sparse_record(data, offset, build=DEC04)
            if row.get("error"):
                break
            _following_header(data, row["endOffset"], DEC04)
        except DecodeError:
            break
        if row["handle"] == 32776 and "85" in row["fields"]:
            return row
        offset = row["endOffset"]
    raise ValueError(f'No checked clock in sequence {frame["sequence"]}')


def fit(rows, field, scale):
    start = rows[0]["serverMilliseconds"]
    times = [(row["serverMilliseconds"] - start) / 1000 for row in rows]
    values = [row["state"][field] / scale for row in rows]
    mean_t, mean_v = sum(times) / len(times), sum(values) / len(values)
    rate = sum((t - mean_t) * (v - mean_v) for t, v in zip(times, values)) / sum(
        (t - mean_t) ** 2 for t in times)
    intercept = mean_v - rate * mean_t
    return dict(samples=len(rows), firstSequence=rows[0]["sequence"],
                lastSequence=rows[-1]["sequence"], seconds=times[-1], ratePerSecond=rate,
                maximumResidual=max(abs(v - intercept - rate * t)
                                    for t, v in zip(times, values)))


def audit():
    root = ROOT / "data/local/recording/Ocean-2"
    prior = json.loads((ROOT / "docs/protocol/evidence/"
                       "ocean2-only-behavior-measurements.json").read_text())["starfishHealing"]
    groups = {key: prior[key] for key in ("baselineRows", "cleanRows", "noTargetRecoveryRows")}
    wanted = {}
    for name, rows in groups.items():
        for row in rows:
            wanted.setdefault(row["source"]["sequence"], []).append((name, row))
    tracks = {name: [] for name in groups}
    last_sequence = max(wanted)
    for frame in dec04_frames(read_events(root)):
        if frame["sequence"] > last_sequence:
            break
        if frame["sequence"] not in wanted:
            continue
        assert frame["connection"] == "page:36285.65" and frame["world"]["epoch"] == 1
        clock = clock_record(frame)
        data = frame["logical"][:frame["world"]["entityEndOffset"]]
        for name, previous in wanted[frame["sequence"]]:
            offset = previous["source"]["offset"]
            assert struct.unpack_from("<I", data, offset)[0] == previous["handle"]
            flags = data[offset + 4] ^ DEC04.header_xor
            if flags & DEC04.full_flag:
                row = full_record(data, offset, build=DEC04)
                fields = {"11": row["healthBytes"][0], "29": row["x"], "31": row["y"],
                          "32": row["angle"], "35": row["mobState"]}
            else:
                row = sparse_record(data, offset, build=DEC04)
                assert not row.get("error")
                fields = row["fields"]
            _following_header(data, row["endOffset"], DEC04)
            state = {key: previous[key] for key in
                     ("x", "y", "angle", "health", "mobState", "effects") if key in previous}
            for key, label in (("11", "health"), ("29", "x"), ("31", "y"),
                               ("32", "angle"), ("35", "mobState")):
                if key in fields:
                    assert state[label] == fields[key], (frame["sequence"], key)
            tracks[name].append(dict(sequence=frame["sequence"], tick=frame["world"]["tick"],
                handle=row["handle"], offset=offset, serverMilliseconds=clock["fields"]["85"],
                clockOffset=clock["offset"], clockRecordHex=data[
                    clock["offset"]:clock["endOffset"]].hex(),
                recordHex=data[offset:row["endOffset"]].hex(), changedFields=fields, state=state))
    assert all(len(tracks[key]) == len(groups[key]) for key in groups)
    baseline = tracks["baselineRows"]
    pursuit = [row for row in baseline if 521915 <= row["tick"] <= 521955]
    recovery = [row for row in baseline if 521975 <= row["tick"] <= 522040]
    clean = [row for row in tracks["cleanRows"] if 523280 <= row["tick"] <= 523315]
    assert all(row["state"]["mobState"] == 3 for row in recovery + clean)
    assert len({row["state"]["angle"] for row in recovery}) == 1
    return dict(schema="world.starfish-calibration/1", recording="Ocean-2",
        buildHash=DEC04.build_hash, eventsSha256=digest(root / "events.ndjson"),
        method=[
            "Re-decode exact sequence/offset witnesses from the prior checked Ocean-2 audit.",
            "Decode field85 at an established leading entity boundary in the same snapshot.",
            "Check every changed health/position/angle/state against the retained trajectory.",
            "Fit normalized HP and wire angle against server monotonic milliseconds.",
            "No socket mixing, receive-time fit, credential export, or complete replay claim."
        ],
        measurements=dict(
            pursuitWireAngle=fit(pursuit, "angle", 65536 / math.tau),
            mythicRecovery=fit(recovery, "health", 255),
            legendaryRecovery=fit(clean, "health", 255)),
        clientComparison=dict(
            recordingClient=dict(path="reference/367f7f58/client.wasm",
                sha256=digest(ROOT / "reference/367f7f58/client.wasm"), starfishDrawFunction=6371,
                nativeSpinRadiansPerSecond="5 * easedAggro - 2 * easedDefensive",
                stateBlend="1 - pow(0.7, frameSeconds * 60)"),
            currentClient=dict(path="reference/52618cae/client.wasm",
                sha256=digest(ROOT / "reference/52618cae/client.wasm"), starfishDrawFunction=7408,
                finding="Health-dependent limb drawing remains; state-dependent spin is absent."),
            method="Static WABT disassembly of both local originals; not a native runtime trace."),
        limitations=[
            "Only the selected Mythic/Legendary recovery windows calibrate untreated healing.",
            "The no-target witness has effects6 and is excluded from untreated healing fits.",
            "State snapshots retain unchanged values from the earlier checked trajectory.",
            "One third maxHP/s is a recording fit, not recovered official server source.",
            "Transferring old native spin into current wire facing preserves the recorded appearance; "
            "historical render-frame phase and server-tick phase can differ slightly."
        ], witnesses=tracks)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = json.dumps(audit(), indent=2) + "\n"
    if args.output:
        args.output.write_text(result)
    else:
        print(result, end="")


if __name__ == "__main__":
    main()
