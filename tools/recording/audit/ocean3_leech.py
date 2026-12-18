#!/usr/bin/env python3
"""Reproduce Ocean-3 Leech radii, spacing, attachment and health witnesses."""

import argparse
from collections import Counter, defaultdict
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
TARGETS = {7515037, 10881197, 8201947}
ATTACHMENT_SEQUENCES = {18597, 63702, 84785}
PULSE_SEQUENCES = {84785, 84928, 85051, 85185}


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def stamp(frame):
    return {key: frame[key] for key in ("sequence", "connection", "relativeMs")} | {
        "epoch": frame["world"]["epoch"], "tick": frame["world"]["tick"]}


def witness(frame, row):
    return dict(source=stamp(frame) | dict(offset=row["offset"]), handle=row["handle"],
                recordHex=frame["logical"][row["offset"]:row["endOffset"]].hex(),
                fields=row.get("namedFields", {}))


def distribution(values):
    return dict(samples=len(values), minimum=min(values), median=statistics.median(values),
                maximum=max(values))


def audit(recording, spec_path):
    spec = load_recording_spec(spec_path)
    if spec.build_hash != BUILD:
        raise ValueError(f"This audit requires Ocean-3 build {BUILD}")
    raw_spec = json.loads(spec_path.read_text())
    radii, spacing = defaultdict(Counter), defaultdict(list)
    geometry_witnesses, heads, target_radii = {}, {}, {}
    snapshots, diagnostics = 0, Counter()
    for frame in decoded_frames(read_events(recording), build=spec):
        if frame.get("error"):
            diagnostics[frame["error"]] += 1
        if "world" not in frame:
            continue
        snapshots += 1
        full = {row["handle"]: row for row in scan_records(frame["logical"], build=spec)[1]
                if row.get("followingBoundaryChecked")}
        for handle, row in full.items():
            if handle in TARGETS:
                target_radii.setdefault(handle, dict(source=stamp(frame), radius=row["radius"]))
            mob = row.get("mob", {})
            if mob.get("type") not in (34, 35):
                continue
            rarity = mob["rarity"]
            radii[(mob["type"], rarity)][row["radius"]] += 1
            if mob["type"] == 34:
                heads[handle] = row
                continue
            previous = full.get(row["namedFields"]["segment_leader"])
            if previous and previous.get("mob", {}).get("type") in (34, 35):
                distance = math.hypot(row["x"] - previous["x"], row["y"] - previous["y"])
                spacing[rarity].append(distance / row["radius"])
                geometry_witnesses.setdefault(rarity, dict(
                    previous=witness(frame, previous), body=witness(frame, row),
                    centerDistance=distance, centerDistanceOverWireRadius=distance / row["radius"]))

    needles = {handle: struct.pack("<I", spec.encode_u32(handle)) for handle in heads.keys() | TARGETS}
    states, epochs, attached_distances = {}, {}, defaultdict(list)
    attachments, pulses = [], []
    for frame in decoded_frames(read_events(recording), build=spec):
        if "world" not in frame:
            continue
        connection = frame["connection"]
        epoch = frame["world"]["epoch"]
        if epochs.get(connection) != epoch:
            states[connection] = {}
            epochs[connection] = epoch
        state = states[connection]
        for handle in frame["world"]["deleted"]:
            state.pop(handle, None)
        data = frame["logical"][:frame["world"]["entityEndOffset"]]
        rows = {}
        for handle, needle in needles.items():
            offset = data.find(needle, frame["world"]["entityOffset"])
            while offset >= 0:
                try:
                    row = sparse_record(data, offset, build=spec)
                    if "error" not in row:
                        _following_header(data, row["endOffset"], spec)
                        rows[handle] = row
                except DecodeError:
                    pass
                offset = data.find(needle, offset + 4)
        for handle, row in rows.items():
            state.setdefault(handle, {}).update(row.get("namedFields", {}))
        for handle, row in rows.items():
            if handle not in heads:
                continue
            head = state[handle]
            target = head.get("segment_leader")
            flower = state.get(target, {})
            if not target or target not in rows:
                continue
            # Both coordinates of both entities must be present in THIS snapshot.
            geometry = ("position_x", "position_y")
            if not all(key in rows[entity].get("namedFields", {})
                       for entity in (handle, target) for key in geometry):
                continue
            distance = math.hypot(head["position_x"] - flower["position_x"],
                                  head["position_y"] - flower["position_y"])
            if head.get("health", 255) > 0:
                attached_distances[heads[handle]["mob"]["rarity"]].append(distance)
            if frame["sequence"] in ATTACHMENT_SEQUENCES:
                attachments.append(dict(head=witness(frame, row), flower=witness(frame, rows[target]),
                    headRadius=heads[handle]["radius"], targetRadius=25,
                    centerDistance=distance,
                    expectedCenterDistance=25 + .6 * heads[handle]["radius"]))
        if frame["sequence"] in PULSE_SEQUENCES:
            pulses.append(dict(source=stamp(frame),
                head=witness(frame, rows[10980100]), flower=witness(frame, rows[8201947]),
                combatNumbers=[row for row in frame.get("worldCommands", {}).get("records", [])
                               if row.get("commandName") == "combat_number"]))

    # The original canvas at 666 s shows level 110 and Antennae as the only active
    # equipped petal. These talent bits select Health VIII (8.16), no body damage.
    talent_bits = "80ff01003f000000f00000000000"
    maximum_health = round((243 ** (54 / 73)) * 1632)
    for index, row in enumerate(pulses):
        row.update(pulseAfterAttachment=index,
                   predictedFlowerHealthByte=math.floor(255 * (maximum_health - 810 - index * 567)
                                                        / maximum_health),
                   predictedHeadHealthByte=math.floor(255 * min(32400, 32400 - 1359.422119140625
                                                               + index * 567) / 32400))
        assert row["flower"]["fields"]["health"] == row["predictedFlowerHealthByte"]
        assert row["head"]["fields"]["health"] == row["predictedHeadHealthByte"]
    assert len(pulses) == 4 and len(attachments) == 3
    metadata = json.loads((recording / "metadata.json").read_text())
    video = next(value for value in metadata["videos"].values()
                 if value["wallTimeMs"] - metadata["startedAt"] <= 666000
                 < value.get("stoppedAt", value["wallTimeMs"]) - metadata["startedAt"])
    return dict(schema="world.ocean3-leech-audit/1", recording="data/local/recording/Ocean-3",
        buildHash=BUILD, protocolIdentifier=spec.handshake_protocol_identifier,
        spec=str(spec_path.relative_to(ROOT)) if spec_path.is_relative_to(ROOT) else str(spec_path),
        specSha256=digest(spec_path), eventsSha256=digest(recording / "events.ndjson"),
        wasmEvidence=raw_spec["evidence"], worldSnapshots=snapshots, decodeErrors=dict(diagnostics),
        method=[
            "Use the existing static-Wasm-recognized Ocean-3 spec, never an older frozen codec.",
            "Inventory only full records with a checked following-record boundary.",
            "Measure body/leader spacing only when both full records are in one snapshot.",
            "Find sparse updates by known full handles; require a complete terminator and following boundary.",
            "Attachment geometry requires both x/y coordinates of both entities in the same snapshot.",
            "Health pulses are from one socket; no cross-socket or arrival-time state merging.",
            "Export entity records and bounded combat-number commands, never handshake or whole-frame bytes."],
        radii=[dict(mob=mob, rarity=rarity, observations=dict(counts))
               for (mob, rarity), counts in sorted(radii.items())],
        bodyCenterDistanceOverWireRadius={str(rarity): distribution(values)
                                         for rarity, values in sorted(spacing.items())},
        geometryWitnesses={str(rarity): value for rarity, value in sorted(geometry_witnesses.items())},
        explicitFlowerRadii={str(handle): value for handle, value in sorted(target_radii.items())},
        liveAttachedCenterDistances={str(rarity): distribution(values)
                                     for rarity, values in sorted(attached_distances.items())},
        attachmentWitnesses=attachments, cleanAttachmentHealthPulses=pulses,
        flowerHealthModel=dict(canvasLevel=110, talentBits=talent_bits, healthTalentMultiplier=8.16,
            cappedStatLevel=55, maximumHealth=maximum_health,
            formula="round(pow(243,54/73)*1632)",
            formulaSource="tools/client/extract-level-stats.mjs:78-81,138",
            canvas=dict(file=video["file"], recordingTimeMs=666000,
                        segmentOffsetSeconds=(666000 + metadata["startedAt"] - video["wallTimeMs"]) / 1000,
                        observed="Native UI level110; only Antennae active, all nine other active slots empty.")),
        conclusions=[
            "Observed head/body radii are identical per rarity: C12.5/U15/E23.75/L37.5/M62.5.",
            "Normal body center distance is 1.6 times the wire radius; turns can compress the chain.",
            "Live L/M head attachment rest distance is flower radius25 plus 0.6 times the head wire radius.",
            "The isolated L attachment loses Body Damage810 once at first contact, then Lifesteal567 once per second.",
            "The head heals567 per pulse, reaching max health after three pulses in the clean window.",
            "The first clean lifesteal pulse follows attachment by25 server ticks (about one second), not immediately."],
        references=["reference/wiki/en/mobs/Leech.md", "reference/wiki/zh/mobs/水蛭.md"],
        limitations=[
            "A known-layout full inventory and exact-handle sparse scan are not a complete world replay.",
            "Only C/U/E/L/M wire radii occur; other rarities use the established rarity scale, not direct measurements here.",
            "No isolated live C/U/E attachment geometry was observed; their rest distance generalizes the L/M fit.",
            "The interval is supported by same-socket tick separation and approximate recording time, not a fixed-rate claim for every world.",
            "The clean flower max-health model reuses the client-extracted level formula and canvas-observed level/loadout.",
            "This does not isolate armor, shields, evasion, healing reduction or lethal/overkill effects on lifesteal healing.",
            "No attachment escape radius or aggression-radius change is established by these witnesses."])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--recording", type=Path, default=ROOT / "data/local/recording/Ocean-3")
    parser.add_argument("--spec", type=Path, default=ROOT / f"data/local/recognize/{BUILD}.json")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = json.dumps(audit(args.recording, args.spec), indent=2) + "\n"
    if args.output:
        args.output.write_text(result)
    else:
        print(result, end="")


if __name__ == "__main__":
    main()
