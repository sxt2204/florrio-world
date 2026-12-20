#!/usr/bin/env python3
"""Retain Pyramid packets proving that transmission extends beyond the light mask."""

import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import sys
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from tools.recording.analyze import decoded_frames, read_events
from tools.recording.audit import factory_wire
from tools.recording.audit.pyramid_protocol import BUILD, EVENTS_SHA256, pyramid_full
from tools.recording.specification import load_recording_spec

CONNECTION = "page:40411.66"
SEQUENCES = (7936, 7956, 7977, 8003)
HANDLES = (1869832, 1084343, 3178636, 1641028, 1870544, 1049754)


def reference(frame, row):
    return dict(sequence=frame["sequence"], relativeMs=frame["relativeMs"],
                epoch=frame["world"]["epoch"], tick=frame["world"]["tick"],
                handle=row["handle"], offset=row["offset"],
                endOffset=row["endOffset"], boundary=row["boundary"])


def audit(recording, specification):
    spec = load_recording_spec(specification)
    if spec.build_hash != BUILD:
        raise ValueError("Pyramid visibility audit requires the recorded f7110071 build")
    with (recording / "events.ndjson").open("rb") as source:
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    if digest != EVENTS_SHA256:
        raise ValueError("Pyramid recording identity changed")
    metadata = json.loads((recording / "metadata.json").read_text())
    catalog = json.loads((ROOT / "data/catalog/catalog.json").read_text())
    registries = {name: {row["id"] for row in catalog[name + "s"]}
                  for name in ("mob", "petal")}
    known, states = defaultdict(set), defaultdict(dict)
    counts, witnesses = Counter(), []
    # Match the existing offline Pyramid audit's reviewed full-record reader.
    with patch("tools.recording.entities.full_record", pyramid_full), \
            patch("tools.recording.audit.factory_wire.full_record", pyramid_full):
        for frame in decoded_frames(read_events(recording), build=spec):
            if frame["sequence"] > SEQUENCES[-1]:
                break
            if frame.get("connection") != CONNECTION or "world" not in frame:
                continue
            group = CONNECTION, frame["world"]["epoch"]
            entities = states[group]
            for handle in frame["world"]["deleted"]:
                entities.pop(handle, None)
            rows, stops, discarded = factory_wire.observations(
                frame, spec, known[group], registries)
            counts["worldFramesThroughLastWitness"] += 1
            counts["parseStopsThroughLastWitness"] += len(stops)
            counts["discardedCandidatesThroughLastWitness"] += discarded
            camera, updates = None, {}
            for row in rows:
                handle, named = row["handle"], row.get("namedFields", {})
                if row["flags"] & spec.full_flag:
                    entities[handle] = {
                        key: row[key] for key in ("handle", "x", "y", "radius", "mob")
                        if key in row}
                    entities[handle]["fullRecord"] = reference(frame, row)
                entity = entities.setdefault(handle, {"handle": handle})
                for key, axis in (("position_x", "x"), ("position_y", "y"),
                                  ("radius", "radius")):
                    if key in named:
                        entity[axis] = named[key]
                if all(key in named for key in ("camera_x", "camera_y")):
                    camera = dict(x=named["camera_x"], y=named["camera_y"],
                                  record=reference(frame, row))
                explicit_position = (all(key in row for key in ("x", "y")) or
                                     all(key in named for key in ("position_x", "position_y")))
                if explicit_position:
                    updates[handle] = row
            if frame["sequence"] not in SEQUENCES:
                continue
            if stops or discarded or camera is None:
                raise ValueError("Witness must have a complete cursor walk and explicit camera XY")
            mobs = []
            for handle in HANDLES:
                entity, row = entities.get(handle, {}), updates.get(handle)
                if row is None or "mob" not in entity:
                    continue
                if row["boundary"] != "entity-block-cursor":
                    raise ValueError("Witness cannot depend on a scanned candidate")
                dx, dy = entity["x"] - camera["x"], entity["y"] - camera["y"]
                mobs.append(entity.copy() | dict(
                    deltaX=dx, deltaY=dy, distance=math.hypot(dx, dy),
                    positionRecord=reference(frame, row),
                    fullInThisPacket=bool(row["flags"] & spec.full_flag)))
            if not mobs:
                raise ValueError("Missing expected recorded mob geometry")
            witnesses.append(dict(sequence=frame["sequence"], tick=frame["world"]["tick"],
                                  relativeMs=frame["relativeMs"],
                                  sourceRelativeMs=frame["wallTimeMs"] - metadata["startedAt"],
                                  camera=camera, parseStops=stops, mobs=mobs))
    if [row["sequence"] for row in witnesses] != list(SEQUENCES):
        raise ValueError("Missing a requested witness packet")
    video = next(video for video in metadata["videos"].values()
                 if video["wallTimeMs"] <= metadata["startedAt"] + 74000 < video["stoppedAt"])
    return dict(
        schema="world.pyramid-visibility-recording/1", buildHash=BUILD,
        recording=str(recording.relative_to(ROOT)), eventsSha256=digest,
        connection=CONNECTION, counts=dict(counts), witnesses=witnesses,
        video=dict(file=video["file"], width=video["width"], height=video["height"],
                   startRelativeMs=video["wallTimeMs"] - metadata["startedAt"],
                   inspectRelativeMs=74000,
                   seekSeconds=(metadata["startedAt"] + 74000 - video["wallTimeMs"]) / 1000),
        conclusion="Ordinary unlit mobs receive full records and continuing position updates outside the player's light circle; transmission is consistent with viewport AOI, not illumination-only filtering.",
        limitations=[
            "Selected early Pyramid packets, not a census of the complete 45-minute recording.",
            "Every retained witness has a complete entity-block cursor walk, explicit same-packet camera XY and explicit same-packet mob XY; earlier partial full-layout coverage is not treated as absence.",
            "The video establishes the visible light mask; distance from the camera alone cannot exclude other players, drops, portals or Bulbs as light sources.",
            "A full record proves transmission, not entity birth or an exact AOI entry boundary.",
            "This distinguishes illumination from transmission; it does not recover exact official viewport constants or prove that every entity category uses identical rules.",
        ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--recording", type=Path, default=ROOT / "data/local/recording/Pyramid")
    parser.add_argument("--spec", type=Path, default=ROOT / "data/local/blind-test/f7110071.json")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.write_text(json.dumps(audit(args.recording, args.spec), indent=2) + "\n")


if __name__ == "__main__":
    main()
