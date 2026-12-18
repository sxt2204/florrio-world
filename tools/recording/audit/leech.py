#!/usr/bin/env python3
"""Recheck bounded Ocean-2 Leech link and geometry witnesses."""

import argparse
from collections import defaultdict
import hashlib
import json
import math
from pathlib import Path
import statistics
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from tools.recording.analyze import read_events
from tools.recording.audit.sewers_wire import sparse_for_handles
from tools.recording.audit.support import dec04_frames
from tools.recording.entities import scan_records
from tools.recording.versions import DEC04

HEAD = 5673522
FLOWER = 4590499
WITNESSES = {
    41292: "before-attachment",
    41313: "last-observed-alive",
    41297: "first-link-and-death",
    41319: "link-on-fourth-socket",
    41306: "link-on-fifth-socket",
    41322: "link-on-first-socket",
    41383: "link-on-second-socket",
    41394: "post-death-following",
}


def source(frame, row):
    return dict(sequence=frame["sequence"], connection=frame["connection"],
                epoch=frame["world"]["epoch"], tick=frame["world"]["tick"],
                relativeMs=frame["relativeMs"], offset=row["offset"])


def witness(frame, row):
    data = frame["logical"]
    return dict(source=source(frame, row), handle=row["handle"],
                recordHex=data[row["offset"]:row["endOffset"]].hex(),
                fields=row["fields"])


def spacing_summary(values):
    values = sorted(values)
    return dict(samples=len(values), minimum=values[0],
                median=statistics.median(values), maximum=values[-1],
                withinOnePercentOfTwo=sum(abs(value - 2) < .02 for value in values))


def audit(recording):
    distances = defaultdict(list)
    heads, bodies, identities, samples = {}, {}, [], []
    for frame in dec04_frames(read_events(recording)):
        if not frame.get("connection", "").startswith("page:36285.6") or "world" not in frame:
            continue
        if frame["connection"] == "page:36285.65":
            full = {row["handle"]: row for row in
                    scan_records(frame["logical"], build=DEC04)[1]
                    if row.get("mob", {}).get("type") in (34, 35)}
            for handle, row in full.items():
                if row["mob"]["type"] == 34:
                    heads.setdefault(handle, row)
                    if handle == HEAD and not identities:
                        identities.append(dict(source=source(frame, row), handle=handle,
                            recordHex=frame["logical"][row["offset"]:row["endOffset"]].hex(),
                            radius=row["radius"], mob=row["mob"],
                            owner=row["petalOwner"], attachedSource=row["attachedSource"],
                            segmentLeader=row["segmentLeader"]))
                    continue
                bodies.setdefault(handle, row)
                previous = full.get(row["segmentLeader"])
                if previous:
                    distance = math.hypot(row["x"] - previous["x"],
                                          row["y"] - previous["y"])
                    distances[row["mob"]["rarity"]].append(distance / row["radius"])
        if frame["sequence"] not in WITNESSES:
            continue
        owned = {handle for handle, row in bodies.items() if row["petalOwner"] == HEAD}
        rows = list(sparse_for_handles(frame, {HEAD, FLOWER} | owned))
        head = next(row for row in rows if row["handle"] == HEAD)
        flower = next(row for row in rows if row["handle"] == FLOWER)
        a, b = head["fields"], flower["fields"]
        direction = math.atan2(b["31"] - a["31"], b["29"] - a["29"])
        angle = a["32"] * math.tau / 65536
        dead_bodies = [row for row in rows if row["handle"] in owned
                       and row["fields"].get("11") == 0]
        samples.append(dict(name=WITNESSES[frame["sequence"]],
            head=witness(frame, head), flower=witness(frame, flower),
            centerDistance=math.hypot(b["29"] - a["29"], b["31"] - a["31"]),
            facingErrorRadians=math.remainder(angle - direction, math.tau),
            bodyZeroHealthCount=len(dead_bodies),
            bodyRenderFlags=sorted({row["fields"].get("28") for row in dead_bodies})))
    assert len(samples) == len(WITNESSES) and len(identities) == 1
    with (recording / "events.ndjson").open("rb") as events:
        events_digest = hashlib.file_digest(events, "sha256").hexdigest()
    return dict(schema="world.leech-ocean2-attachment/1",
        recording="data/local/recording/Ocean-2", buildHash=DEC04.build_hash,
        eventsSha256=events_digest,
        method=[
            "Inventory known, boundary-checked Leech full records on the main .65 connection.",
            "Measure only body/previous-segment pairs with both full records in one snapshot.",
            "Decode exact known handles on selected snapshots using checked sparse boundaries.",
            "Head and flower geometry comes from the same snapshot; no cross-socket carry-forward.",
            "Retain entity records only, with no authentication or whole WebSocket frames."
        ],
        inventory=dict(heads=len(heads), bodies=len(bodies)),
        bodyCenterDistanceOverRadius={str(key): spacing_summary(values)
                                      for key, values in sorted(distances.items())},
        identities=identities, samples=sorted(samples, key=lambda row: row["head"]["source"]["tick"]),
        interpretation=[
            "Normal body/previous-segment center distance is two equal segment radii.",
            "The Epic head has radius19. Its field87 changes from zero to flower4590499.",
            "Linked head/flower center distance is 44 (19+25), and head facing follows the link.",
            "No attached_source44 or owner43 changes occur in the selected link updates.",
            "The original f6380 line walk stops before non-Leech descriptors, so the flower "
            "is a link target but not another body-polyline vertex."
        ],
        limitations=[
            "The first observed head link coincides with whole-chain health0/render_flags1.",
            "This establishes the native reference and post-contact geometry, not an isolated "
            "live attachment trigger, exact threshold, first lifesteal phase, or escape rule.",
            "A few full pairs are compressed below two radii; this is not a rigid-distance proof.",
            "The five sockets report distinct ticks and are not assumed to be duplicate frames.",
            "Sparse/full scans with known schemas are not a complete sequential world replay.",
            "f6380 semantics are static WAT observations, not a native runtime execution trace."
        ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--recording", type=Path, default=ROOT / "data/local/recording/Ocean-2")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    text = json.dumps(audit(args.recording), indent=2) + "\n"
    if args.output:
        args.output.write_text(text)
    else:
        print(text, end="")


if __name__ == "__main__":
    main()
