"""Audit Pyramid render multiplier, Map and changing-state recording evidence."""

import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import sys
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from tools.recording.analyze import decoded_frames, read_events
from tools.recording.audit import factory_wire
from tools.recording.entities import (
    _following_header, full_record, read_tags, read_value,
)
from tools.recording.protocol import DecodeError, Reader
from tools.recording.specification import load_recording_spec
from tools.protocol.recognizer.module import Module

BUILD = "f7110071a60f81ca27e12ce7fd823fc74b22eb96"
EVENTS_SHA256 = "3642c8b962843a59c0c141497da28d40f66fbe1087de08687011a408ec9a3a51"
WASM_SHA256 = "895142b273568fad13afc2a89ae86375c1bd56dd8588814954e9a00a562b9a43"


def recording_light_source(specification):
    artifact = specification.parent / BUILD / "client.wasm"
    module = Module(artifact)
    if module.sha256 != WASM_SHA256:
        raise ValueError("Pyramid recording client identity changed")
    body = module.functions[2017]
    checks = [
        (13344, ["f32.const 0x1.9p+7", "local.set 30"]),
        (13360, ["f32.const 0x1.2cp+7", "local.set 30"]),
        (13379, ["i32.const 55", "i32.ne", "br_if 0", "f32.const 0x1.f4p+10"]),
        (13385, ["i32.const 2047", "i32.gt_u", "br_if 1"]),
        (13391, ["i32.const 100", "i32.mul", "i32.const 200", "i32.add"]),
        (13411, ["i32.load8_u offset=36", "br_if 0", "f32.const 0x1.9p+4"]),
        (13466, ["f32.load offset=92", "f32.mul", "f32.add"]),
        (19705, ["f32.const 0x1.9p+4", "f32.add", "f32.mul"]),
    ]
    for start, sequence in checks:
        if body[start:start + len(sequence)] != tuple(sequence):
            raise ValueError(f"recording client light source changed at f2017:{start}")
    return dict(path=str(artifact.relative_to(ROOT)), sha256=module.sha256,
                function=2017, method="Original recording-client instruction checks; not a frame measurement.",
                checkedSequences=[dict(instruction=start, instructions=sequence)
                                  for start, sequence in checks],
                bases=dict(player=200, summon=150, drop=25, portal=200,
                           bulb=[200, 300, 400, 500, 600, 700, 800, 900, 2000, 2000]),
                formula="base + effective body radius; native circle adds 25 and multiplies by its animation factor")


class PackedReader(Reader):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.bit = 0

    def align(self):
        if self.bit:
            self.offset += 1
            self.bit = 0

    def take(self, size):
        self.align()
        return super().take(size)

    def boolean(self):
        if self.offset >= len(self.data):
            raise DecodeError("truncated packed boolean")
        result = bool(self.data[self.offset] & (1 << self.bit))
        self.bit += 1
        if self.bit == 8:
            self.offset += 1
            self.bit = 0
        return result


def pyramid_full(data, offset, build):
    try:
        return full_record(data, offset, build)
    except DecodeError:
        pass
    reader = PackedReader(data, offset, build=build)
    handle, flags = reader.number("I"), reader.number("B") ^ build.header_xor
    if not handle or not flags & build.full_flag or flags & build.skip_components_flag:
        raise DecodeError("not a supported Pyramid full record")
    if flags & build.component_bitmask_flag:
        mask = reader.raw_u32() & 0x3fffffff
    else:
        mask = sum(1 << (identity - 1) for identity in read_tags(reader, 30))
    if not mask & (1 << 26) or not flags & build.extended_header_flag:
        raise DecodeError("not an extended effect-component record")
    definitions = {row["id"]: row for row in build.full_component_readers}
    values = {}
    for identity in range(1, 31):
        if not mask & (1 << (identity - 1)):
            continue
        if identity == 27:
            # f1465:26615..26992. The sixteen optional full entries use packed
            # booleans, unlike sparse status_labels' indexed presence bytes.
            values["effect_flags"] = reader.number("H")
            values["effect_scalar"] = reader.number("f")
            labels = []
            for _ in range(16):
                if not reader.boolean():
                    labels.append(None)
                    continue
                variant = reader.varuint()
                if variant in (0, 1):
                    payload = read_value(reader, "descriptor")
                elif variant in (2, 3):
                    payload = reader.varuint()
                else:
                    raise DecodeError("unknown full effect label variant")
                labels.append(dict(variant=variant, value=payload,
                                   flags=reader.number("B"), number=reader.varuint()))
            values["full_status_labels"] = labels
            values["render_multiplier"] = reader.number("f")
            if reader.boolean():
                values["effect_tail"] = [reader.number("B"), reader.varuint()]
            continue
        definition = definitions.get(identity)
        if definition is None or definition.get("withoutExtended"):
            raise DecodeError(f"unsupported extended full component {identity}")
        for member in definition["members"]:
            name, kind = member["name"], member["type"]
            values[name] = ([read_value(reader, kind) for _ in range(member["count"])]
                            if "count" in member else read_value(reader, kind))
    reader.align()
    result = dict(offset=offset, endOffset=reader.offset, handle=handle, flags=flags,
                  componentMask=mask, namedFields=values,
                  boundary="pyramid-extended-full-candidate",
                  following=_following_header(data, reader.offset, build),
                  followingBoundaryChecked=True)
    for name in ("radius", "x", "y", "angle", "parent"):
        if name in values:
            result[name] = values[name]
    for name in ("petal", "mob"):
        if f"{name}_descriptor" in values:
            result[name] = dict(values[f"{name}_descriptor"],
                                flags=values[f"{name}_flags"])
    return result


def reference(frame, row):
    return dict(connection=frame["connection"], epoch=frame["world"]["epoch"],
                tick=frame["world"]["tick"], sequence=frame["sequence"],
                relativeMs=frame.get("relativeMs"), handle=row["handle"],
                offset=row["offset"], endOffset=row["endOffset"],
                boundary=row["boundary"])


def audit(recording, specification, connections):
    spec = load_recording_spec(specification)
    if spec.build_hash != BUILD:
        raise ValueError("Pyramid audit requires the recorded f7110071 build")
    with (recording / "events.ndjson").open("rb") as source:
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    if digest != EVENTS_SHA256:
        raise ValueError("Pyramid recording identity changed")
    light_source = recording_light_source(specification)
    counts, multipliers = Counter(), Counter()
    known, witnesses, transitions = defaultdict(set), defaultdict(list), []
    states = {}
    catalog = json.loads((ROOT / "data/catalog/catalog.json").read_text())
    registries = {name: {row["id"] for row in catalog[name + "s"]}
                  for name in ("mob", "petal")}
    # Only this offline process uses the extended reader; shared parsers retain
    # their reviewed rejection boundary.
    with patch("tools.recording.entities.full_record", pyramid_full), \
            patch("tools.recording.audit.factory_wire.full_record", pyramid_full):
        for frame in decoded_frames(read_events(recording), build=spec):
            if frame.get("connection") not in connections or "world" not in frame:
                continue
            group = frame["connection"], frame["world"]["epoch"]
            rows, stops, discarded = factory_wire.observations(
                frame, spec, known[group], registries)
            counts["worldFrames"] += 1
            counts["parseStops"] += len(stops)
            counts["discardedCandidates"] += discarded
            for row in rows:
                counts["records"] += 1
                fields, named = row.get("fields", {}), row.get("namedFields", {})
                evidence = reference(frame, row)
                if "render_multiplier" in named:
                    value = named["render_multiplier"]
                    category = next((name for name in ("mob", "petal") if name in row), "other")
                    descriptor = row.get(category, {})
                    bucket = category, descriptor.get("type"), descriptor.get("rarity"), value
                    multipliers[bucket] += 1
                    label = "renderMultiplier:" + repr(bucket)
                    if len(witnesses[label]) < 3:
                        witnesses[label].append(evidence | dict(value=value, namedFields=named))
                for field in ("42", "43", "95", "104", "82"):
                    if field not in fields:
                        continue
                    value = fields[field]
                    if field == "82" and value.get("variant") != 1:
                        continue
                    key = group + (row["handle"], field)
                    if states.get(key) == value:
                        continue
                    states[key] = value
                    transitions.append(evidence | dict(field=int(field), value=value))
            if counts["worldFrames"] % 3000 == 0:
                print(dict(counts), file=sys.stderr, flush=True)
    return dict(schema="world.pyramid-protocol-audit/1", buildHash=BUILD,
                recording=str(recording.relative_to(ROOT)), eventsSha256=digest,
                recordingClientLighting=light_source,
                counts=dict(counts), renderMultipliers=[
                    dict(category=k, type=t, rarity=r, value=v, count=n)
                    for (k, t, r, v), n in sorted(multipliers.items(), key=lambda row: repr(row[0]))],
                transitions=transitions, witnesses=dict(witnesses),
                limitations=[
                    "Only checked complete layouts and nonoverlapping boundary candidates are accepted.",
                    "Extended player and region/view full components remain unsupported.",
                    "The effects multiplier is not a light radius; native lighting uses entity kinds and body radius.",
                    "Appearance and disappearance do not establish entity birth or pickup by themselves.",
                    "Absence of a changing-state transition does not establish a reset interval.",
                ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--recording", type=Path, default=ROOT / "data/local/recording/Pyramid")
    parser.add_argument("--spec", type=Path, default=ROOT / "data/local/blind-test/f7110071.json")
    parser.add_argument("--connection", action="append", default=[])
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    report = audit(args.recording, args.spec, args.connection or ["page:40411.66"])
    args.output.write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
