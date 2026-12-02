#!/usr/bin/env python3
"""Compile user-authored orthogonal Tiled JSON maps into indexed geometry."""

import argparse
import base64
import bisect
import hashlib
import json
import math
import os
from collections import Counter
from pathlib import Path
import struct
import tempfile
import zlib


SCHEMA = "tiled-geometry/1"
MAX_LAYER_CELLS = 4_000_000
ALIGNMENTS = {
    "unspecified": (0, 1), "topleft": (0, 0), "top": (0.5, 0),
    "topright": (1, 0), "left": (0, 0.5), "center": (0.5, 0.5),
    "right": (1, 0.5), "bottomleft": (0, 1), "bottom": (0.5, 1),
    "bottomright": (1, 1),
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def encode(value):
    return (json.dumps(value, sort_keys=True, ensure_ascii=False,
                       allow_nan=False, separators=(",", ":")) + "\n").encode("utf-8")


def integer(value, label, minimum=None):
    if type(value) is not int or (minimum is not None and value < minimum):
        raise ValueError(f"{label}: invalid integer {value!r}")
    return value


def number(value, label):
    if type(value) not in (int, float) or not math.isfinite(value):
        raise ValueError(f"{label}: expected a finite number")
    return value


def array(value, label):
    if not isinstance(value, list):
        raise ValueError(f"{label}: expected an array")
    return value


def record(value, label):
    if not isinstance(value, dict):
        raise ValueError(f"{label}: expected an object")
    return value


def records(value, label):
    return (record(item, f"{label}[{i}]") for i, item in enumerate(array(value, label)))


def without(record, *fields):
    return {name: value for name, value in record.items() if name not in fields}


def offset(record, x, y, label):
    return number(record.get(x, 0), f"{label}.{x}"), number(record.get(y, 0), f"{label}.{y}")


def decode_cells(data, encoding, compression, count, label):
    if count > MAX_LAYER_CELLS:
        raise ValueError(f"{label}: too many cells ({count})")
    if isinstance(data, list) and encoding in (None, "csv") and not compression:
        if len(data) != count or any(type(gid) is not int or not 0 <= gid <= 0xffffffff for gid in data):
            raise ValueError(f"{label}: invalid GID array or cell count")
        return iter(data)
    if not isinstance(data, str) or encoding != "base64":
        raise ValueError(f"{label}: unsupported tile encoding {encoding!r}")
    try:
        raw = base64.b64decode("".join(data.split()), validate=True)
        if compression:
            formats = {"gzip": 31, "zlib": 15}
            if compression not in formats:
                raise ValueError(f"unsupported compression {compression!r}")
            stream = zlib.decompressobj(formats[compression])
            raw = stream.decompress(raw, count * 4 + 1)
            if not stream.eof or stream.unused_data:
                raise ValueError("invalid or oversized compressed stream")
    except (ValueError, zlib.error) as error:
        raise ValueError(f"{label}: {error}") from error
    if len(raw) != count * 4:
        raise ValueError(f"{label}: expected {count * 4} decoded bytes, got {len(raw)}")
    return (gid for (gid,) in struct.iter_unpack("<I", raw))


def rotation(angle):
    cardinal = {0: (1, 0), 90: (0, 1), 180: (-1, 0), 270: (0, -1)}
    angle %= 360
    if angle in cardinal:
        return cardinal[angle]
    radians = math.radians(angle)
    return math.cos(radians), math.sin(radians)


def project_shape(obj, transform, label):
    x, y = offset(obj, "x", "y", label)
    width, height = offset(obj, "width", "height", label)
    if min(width, height) < 0:
        raise ValueError(f"{label}: negative shape extent")
    if "template" in obj or obj.get("capsule"):
        raise ValueError(f"{label}: templates and capsule objects are unsupported")
    cosine, sine = rotation(number(obj.get("rotation", 0), f"{label}.rotation"))

    def world(px, py):
        return transform(x + cosine * px - sine * py, y + sine * px + cosine * py)

    for kind, minimum in (("polygon", 3), ("polyline", 2)):
        if kind in obj:
            points = list(records(obj[kind], f"{label}.{kind}"))
            if len(points) < minimum:
                raise ValueError(f"{label}: too few {kind} vertices")
            return {"kind": kind, "points": [world(number(p["x"], f"{label}.vertex.x"),
                                                     number(p["y"], f"{label}.vertex.y"))
                                            for p in points]}
    if obj.get("point"):
        return {"kind": "point", "points": [world(0, 0)]}
    if obj.get("ellipse"):
        center = world(width / 2, height / 2)
        horizontal = world(width, height / 2)
        vertical = world(width / 2, height)
        return {"kind": "ellipse", "center": center,
                "u": [end - start for end, start in zip(horizontal, center)],
                "v": [end - start for end, start in zip(vertical, center)]}
    kind = "text" if "text" in obj else "rectangle"
    return {"kind": kind, "points": [world(0, 0), world(width, 0),
                                     world(width, height), world(0, height)]}


def tile_transform(x, y, width, height, tile_width, tile_height, tile_offset,
                   fill_mode, flags):
    scale_x, scale_y = width / tile_width, height / tile_height
    if fill_mode == "preserve-aspect-fit":
        scale_x = scale_y = min(scale_x, scale_y)
    diagonal_shift = (height - width) / 2 if flags["diagonal"] else 0
    center_x = x + width / 2 + tile_offset[0] * scale_x + diagonal_shift
    center_y = y + height / 2 + tile_offset[1] * scale_y + diagonal_shift

    def transform(px, py):
        u, v = (px - tile_width / 2) * scale_x, (py - tile_height / 2) * scale_y
        if flags["diagonal"]:
            u, v = v, u
        return (center_x + (-u if flags["horizontal"] else u),
                center_y + (-v if flags["vertical"] else v))

    return transform


class MapCompiler:
    def __init__(self, source, path):
        self.source = source
        self.path = path
        self.dependencies = {}
        self.layers = set()
        self.objects = {}
        self.object_refs = []
        self.portals = []
        self.counts = Counter()
        self.warnings = []

    def dependency(self, owner, name, label):
        if not isinstance(name, str) or not name or Path(name).is_absolute():
            raise ValueError(f"{label}: expected a relative dependency path")
        path = (owner.parent / name).resolve()
        if not path.is_relative_to(self.source) or not path.is_file():
            raise ValueError(f"{label}: missing dependency inside source directory: {name}")
        return path

    def read(self, path, role):
        data = path.read_bytes()
        key = path.relative_to(self.source).as_posix()
        if role != "map":
            entry = self.dependencies.setdefault(key, {"sha256": sha(data), "roles": set()})
            entry["roles"].add(role)
        return data

    def image(self, record, owner, label):
        if "image" in record:
            self.read(self.dependency(owner, record["image"], label), "image")

    def properties(self, record, label, owner=None, map_scope=True):
        parsed = {}
        for prop in records(record.get("properties", []), f"{label}.properties"):
            name = prop["name"]
            if not isinstance(name, str) or not name or name in parsed:
                raise ValueError(f"{label}: invalid or duplicate property name {name!r}")
            parsed[name] = prop
            kind, value = prop.get("type", "string"), prop["value"]
            field = f"{label}.properties.{name}"
            if kind == "float":
                number(value, field)
            elif kind in ("int", "object"):
                integer(value, field, 0 if kind == "object" else None)
                if kind == "object" and value and map_scope:
                    self.object_refs.append((field, value))
            elif kind in ("string", "file", "color", "bool", "class"):
                required = {"bool": bool, "class": dict}.get(kind, str)
                if not isinstance(value, required):
                    raise ValueError(f"{field}: expected {kind}")
                if kind == "file" and value:
                    self.read(self.dependency(owner or self.path, value, field), "property-file")
            else:
                self.warnings.append({"at": field, "unknownPropertyType": kind})
        return parsed

    def tileset(self, entry):
        first = integer(entry["firstgid"], "tileset.firstgid", 1)
        if first > 0x0fffffff:
            raise ValueError(f"tileset {first}: firstgid overlaps flag bits")
        label = f"tileset {first}"
        owner = self.path
        if "source" in entry:
            owner = self.dependency(owner, entry["source"], label)
            data = self.read(owner, "tileset")
            definition = record(json.loads(data), label)
        else:
            definition = without(entry, "firstgid")
            data = encode(definition)
        self.image(definition, owner, label)
        self.properties(definition, label, owner, map_scope=False)
        atlas = "image" in definition
        count = integer(definition["tilecount"], f"{label}.tilecount", 0)
        native_size = tuple(integer(definition[field], f"{label}.{field}", 1)
                            for field in ("tilewidth", "tileheight"))
        tiles = {}
        for tile in records(definition.get("tiles", []), f"{label}.tiles"):
            local = integer(tile["id"], f"{label}.tile.id", 0)
            if local in tiles or (atlas and local >= count):
                raise ValueError(f"{label}: invalid or duplicate tile ID {local}")
            tiles[local] = tile
            tile_label = f"{label} tile {local}"
            self.image(tile, owner, tile_label)
            self.properties(tile, tile_label, owner, map_scope=False)
            if not atlas and "image" not in tile:
                raise ValueError(f"{tile_label}: image collection tile has no image")
            if not atlas:
                self.tile_size(tile, native_size, False, tile_label)
            if "objectgroup" in tile:
                group = record(tile["objectgroup"], f"{tile_label}.objectgroup")
                self.properties(group, tile_label, owner, map_scope=False)
                for shape in records(group["objects"], f"{tile_label}.objects"):
                    shape_label = f"{tile_label} object {shape.get('id', '?')}"
                    self.properties(shape, shape_label, owner, map_scope=False)
                    self.shape(shape, lambda x, y: (x, y), shape_label)
        if not atlas and len(tiles) != count:
            raise ValueError(f"{label}: tilecount differs from image collection entries")
        alignment = definition.get("objectalignment", "unspecified")
        render_size = definition.get("tilerendersize", "tile")
        fill_mode = definition.get("fillmode", "stretch")
        if alignment not in ALIGNMENTS or render_size not in ("grid", "tile") or fill_mode not in (
                "stretch", "preserve-aspect-fit"):
            raise ValueError(f"{label}: invalid tile placement settings")
        if definition.get("grid", {}).get("orientation", "orthogonal") != "orthogonal":
            raise ValueError(f"{label}: only orthogonal tileset grids are supported")
        return {"firstgid": first, "source": entry.get("source"), "sha256": sha(data),
                "definition": definition, "tiles": tiles, "atlas": atlas, "count": count,
                "nativeSize": native_size, "alignment": ALIGNMENTS[alignment],
                "offset": offset(definition.get("tileoffset", {}), "x", "y", label),
                "renderSize": render_size, "fillMode": fill_mode}

    def resolve(self, gid, label):
        gid = integer(gid, label, 0)
        if gid > 0xffffffff:
            raise ValueError(f"{label}: GID is outside the u32 range")
        clean = gid & 0x0fffffff
        slot = bisect.bisect_right(self.first_gids, clean) - 1
        if clean == 0 or slot < 0:
            raise ValueError(f"{label}: GID {gid} has no tileset")
        tileset = self.tilesets[slot]
        local = clean - tileset["firstgid"]
        tile = tileset["tiles"].get(local, {})
        if (tileset["atlas"] and local >= tileset["count"]) or (not tileset["atlas"] and not tile):
            raise ValueError(f"{label}: GID {gid} references missing tile {local}")
        flags = {"horizontal": bool(gid & 0x80000000), "vertical": bool(gid & 0x40000000),
                 "diagonal": bool(gid & 0x20000000), "hex120": bool(gid & 0x10000000)}
        return tileset, tile, {"gid": clean, "localId": local, "firstgid": tileset["firstgid"],
                               "flags": flags}

    def shape(self, obj, transform, label):
        if "gid" in obj:
            raise ValueError(f"{label}: tile objects inside tile collision groups are unsupported")
        return project_shape(obj, transform, label)

    @staticmethod
    def tile_size(tile, atlas_size, atlas, label):
        if atlas:
            return atlas_size
        return tuple(integer(tile.get(field, tile.get(f"image{field}")), f"{label}.{field}", 1)
                     for field in ("width", "height"))

    def place(self, gid, x, y, label, obj=None):
        tileset, tile, ref = self.resolve(gid, label)
        native_width, native_height = self.tile_size(tile, tileset["nativeSize"], tileset["atlas"], label)
        if obj is not None:
            width = number(obj.get("width", native_width), f"{label}.width")
            height = number(obj.get("height", native_height), f"{label}.height")
            align_x, align_y = tileset["alignment"]
        else:
            width, height = self.grid if tileset["renderSize"] == "grid" else (native_width, native_height)
            align_x, align_y = 0, 1
        if min(width, height) <= 0:
            raise ValueError(f"{label}: tile placement dimensions must be positive")
        position = tile_transform(-width * align_x, -height * align_y, width, height,
                                  native_width, native_height, tileset["offset"],
                                  tileset["fillMode"], ref["flags"])
        cosine, sine = rotation(number((obj or {}).get("rotation", 0), f"{label}.rotation"))

        def world(px, py):
            u, v = position(px, py)
            return (x + cosine * u - sine * v, y + sine * u + cosine * v)

        group = tile.get("objectgroup", {})
        object_x, object_y = offset(group, "offsetx", "offsety", label)

        def world_collision(px, py):
            return world(px + object_x, py + object_y)

        shapes = [{"objectId": shape.get("id"), "properties": shape.get("properties", []),
                   **self.shape(shape, world_collision, f"{label} tile object {shape.get('id', '?')}")}
                  for shape in group.get("objects", [])]
        return {**ref, "corners": [world(0, 0), world(native_width, 0),
                                   world(native_width, native_height), world(0, native_height)],
                "tileCollision": shapes}

    def layer(self, layer, parent=(0, 0, True, 1), depth=0):
        if depth > 64:
            raise ValueError("more than 64 nested layers")
        layer_id = integer(layer["id"], "layer.id", 1)
        label = f"layer {layer_id}"
        if layer_id in self.layers:
            raise ValueError(f"{label}: duplicate layer ID")
        self.layers.add(layer_id)
        self.properties(layer, label)
        kind = layer["type"]
        self.counts[f"layers.{kind}"] += 1
        dx, dy = offset(layer, "offsetx", "offsety", label)
        visible = layer.get("visible", True)
        opacity = number(layer.get("opacity", 1), f"{label}.opacity")
        if type(visible) is not bool or not 0 <= opacity <= 1:
            raise ValueError(f"{label}: invalid visibility or opacity")
        x, y = parent[0] + dx, parent[1] + dy
        effective = (x, y, parent[2] and visible, parent[3] * opacity)
        result = without(layer, "data", "chunks", "layers", "objects")
        result["effective"] = {"offset": [x, y], "visible": effective[2], "opacity": effective[3]}
        if kind == "group":
            result["layers"] = [self.layer(child, effective, depth + 1)
                                for child in records(layer["layers"], f"{label}.layers")]
        elif kind == "imagelayer":
            # The frozen client uses this exact empty-image layer as the entity
            # insertion marker. Other missing/empty images remain errors.
            if layer.get("name") == "*entities" and layer.get("image") == "":
                result["virtualEntityLayer"] = True
            else:
                self.image(layer, self.path, label)
        elif kind == "objectgroup":
            result["objects"] = [self.map_object(obj, x, y, label)
                                 for obj in records(layer["objects"], f"{label}.objects")]
        elif kind == "tilelayer":
            if ("data" in layer) == ("chunks" in layer):
                raise ValueError(f"{label}: expected exactly one of data or chunks")
            blocks = records(layer["chunks"], f"{label}.chunks") if "chunks" in layer else [layer]
            result["cells"] = []
            for block in blocks:
                result["cells"].append(self.block(block, layer, x, y, label))
        else:
            raise ValueError(f"{label}: unsupported layer type {kind!r}")
        return result

    def block(self, block, layer, x, y, label):
        width = integer(block["width"], f"{label}.width", 0)
        height = integer(block["height"], f"{label}.height", 0)
        col = integer(block.get("x", 0), f"{label}.x")
        row = integer(block.get("y", 0), f"{label}.y")
        label = f"{label} cells ({col},{row})"
        gids = decode_cells(block["data"], layer.get("encoding"), layer.get("compression"),
                            width * height, label)
        result = {"x": col, "y": row, "width": width, "height": height, "nonempty": []}
        tile_width, tile_height = self.grid
        for index, gid in enumerate(gids):
            if gid == 0:
                continue
            cx, cy = col + index % width, row + index // width
            placed = self.place(gid, x + cx * tile_width, y + (cy + 1) * tile_height,
                                f"{label} [{cx},{cy}]")
            self.counts["tiles"] += 1
            self.counts["tileCollisionShapes"] += len(placed["tileCollision"])
            result["nonempty"].append({"x": cx, "y": cy, **placed})
        return result

    def map_object(self, obj, x, y, layer):
        object_id = integer(obj["id"], f"{layer}.object.id", 1)
        label = f"{layer} object {object_id}"
        if object_id in self.objects:
            raise ValueError(f"{label}: duplicate object ID (also at {self.objects[object_id]})")
        self.objects[object_id] = label
        properties = self.properties(obj, label)
        object_type = obj.get("type") or obj.get("class") or ""
        if not isinstance(object_type, str):
            raise ValueError(f"{label}: invalid object type")
        self.counts[f"objects.{object_type}"] += 1
        if object_type == "portal":
            destination_map = properties.get("destinationMap", {})
            destination_id = properties.get("destinationId", {})
            if destination_map.get("type") != "file" or destination_id.get("type") != "int":
                raise ValueError(f"{label}: portal requires file destinationMap and int destinationId")
            target = self.dependency(self.path, destination_map["value"], label)
            self.portals.append({"at": label, "sourceId": object_id,
                                 "target": target.relative_to(self.source).as_posix(),
                                 "targetId": integer(destination_id["value"], f"{label}.destinationId", 1)})
        if "gid" in obj:
            if "template" in obj:
                raise ValueError(f"{label}: object templates are unsupported")
            px, py = offset(obj, "x", "y", label)
            geometry = {"kind": "tile", **self.place(obj["gid"], x + px, y + py, label, obj)}
        else:
            geometry = self.shape(obj, lambda u, v: (x + u, y + v), label)
        return {**obj, "objectType": object_type, "geometry": geometry}

    def compile(self):
        data = self.read(self.path, "map")
        document = record(json.loads(data), "map")
        if document.get("orientation") != "orthogonal":
            raise ValueError("only orthogonal maps are supported")
        self.grid = tuple(integer(document[field], field, 1) for field in ("tilewidth", "tileheight"))
        for field in ("width", "height"):
            integer(document[field], field, 0)
        version = document["tiledversion"]
        if not isinstance(version, str) or not version:
            raise ValueError("expected Tiled version string")
        self.properties(document, "map")
        self.tilesets = sorted((self.tileset(entry) for entry in records(document.get("tilesets", []),
                                "tilesets")), key=lambda item: item["firstgid"])
        self.first_gids = [entry["firstgid"] for entry in self.tilesets]
        if self.first_gids and (self.first_gids[0] != 1 or len(set(self.first_gids)) != len(self.first_gids)):
            raise ValueError("tileset firstgids must be unique and start at 1")
        for low, high in zip(self.tilesets, self.first_gids[1:]):
            maximum_local = low["count"] - 1 if low["atlas"] else max(low["tiles"], default=-1)
            if low["firstgid"] + maximum_local >= high:
                raise ValueError(f"tileset {low['firstgid']}: GID range overlaps tileset {high}")
        layers = [self.layer(layer) for layer in records(document["layers"], "layers")]
        references = []
        for label, target in self.object_refs:
            if target not in self.objects:
                raise ValueError(f"{label}: unresolved object ID {target}")
            references.append({"at": label, "targetId": target, "targetAt": self.objects[target]})
        name = self.path.relative_to(self.source).as_posix()
        return {"schema": SCHEMA, "source": name, "sourceSha256": sha(data), "tiledVersion": version,
                "metadata": without(document, "layers", "tilesets"), "layers": layers,
                "tilesets": [{key: entry[key] for key in ("firstgid", "source", "sha256", "definition")}
                             for entry in self.tilesets],
                "dependencies": {key: {"sha256": value["sha256"], "roles": sorted(value["roles"])}
                                 for key, value in self.dependencies.items()},
                "counts": dict(self.counts), "objectReferences": references, "portals": self.portals,
                "warnings": self.warnings}


def publish(target, data):
    with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as file:
        temporary = Path(file.name)
        try:
            file.write(data)
            file.close()
            os.replace(temporary, target)
        finally:
            temporary.unlink(missing_ok=True)


def compile_directory(source, output):
    if not source.is_dir() or output.is_relative_to(source):
        raise ValueError("use an existing input directory and an output outside it")
    maps = sorted(source.rglob("*.tmj"))
    if not maps:
        raise ValueError(f"no .tmj maps in {source}")
    output.mkdir(parents=True, exist_ok=True)
    results, errors, portals = [], [], []
    objects_by_map = {}
    for path in maps:
        name = path.relative_to(source).as_posix()
        try:
            if not path.resolve().is_relative_to(source):
                raise ValueError("map symlink points outside the source directory")
            compiler = MapCompiler(source, path)
            result = compiler.compile()
            data = encode(result)
            digest = sha(data)
            artifact = f"{digest}.compiled.json"
            publish(output / artifact, data)
            results.append({"source": name, "sourceSha256": result["sourceSha256"],
                            "compiled": artifact, "sha256": digest, "counts": result["counts"],
                            "warnings": result["warnings"], "dependencies": result["dependencies"]})
            objects_by_map[name] = compiler.objects
            portals.extend({"source": name, **link} for link in compiler.portals)
        except (OSError, KeyError, TypeError, ValueError, OverflowError, RecursionError) as error:
            errors.append({"source": name, "error": str(error)})
    graph = []
    for link in portals:
        destination = objects_by_map.get(link["target"], {}).get(link["targetId"])
        if destination is None:
            errors.append({"source": link["source"], "error":
                           f"{link['at']}: unresolved portal {link['target']} object {link['targetId']}"})
        else:
            graph.append({**link, "targetAt": destination})
    index = {"schema": SCHEMA, "maps": results, "portals": graph}
    publish(output / "report.json", encode({**index, "errors": errors}))
    if errors:
        raise ValueError(f"{len(errors)} map(s) failed; see {output / 'report.json'}")
    publish(output / "index.json", encode(index))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="directory of user-authored .tmj files and dependencies")
    parser.add_argument("output", type=Path, help="output directory outside the source tree")
    args = parser.parse_args()
    try:
        compile_directory(args.source.resolve(), args.output.resolve())
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
