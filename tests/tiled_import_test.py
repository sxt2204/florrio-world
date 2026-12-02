import base64
import gzip
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib


IMPORTER = Path(__file__).resolve().parents[1] / "tools" / "maps" / "import.py"


class TiledImportTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.source = self.root / "source"
        self.output = self.root / "compiled"
        (self.source / "tiles").mkdir(parents=True)
        self.image = b'<svg xmlns="http://www.w3.org/2000/svg" width="16" height="8"/>'
        (self.source / "tiles" / "stone.svg").write_bytes(self.image)
        self.save("tiles/stone.tsj", {
            "type": "tileset", "tilecount": 1, "tilewidth": 16, "tileheight": 8,
            "image": "stone.svg", "imagewidth": 16, "imageheight": 8,
            "tiles": [{"id": 0, "objectgroup": {"objects": [
                {"id": 1, "x": 2, "y": 1, "width": 4, "height": 2},
            ]}}],
        })

    def save(self, path, value):
        (self.source / path).write_text(json.dumps(value), encoding="utf-8")

    def write_map(self, name, layers, **fields):
        self.save(name, {"type": "map", "tiledversion": "1.11.0", "orientation": "orthogonal",
                         "width": 8, "height": 1, "tilewidth": 16, "tileheight": 16,
                         "tilesets": [{"firstgid": 1, "source": "tiles/stone.tsj"}],
                         "layers": layers, **fields})

    def run_importer(self, success=True, output=None):
        result = subprocess.run([sys.executable, str(IMPORTER), str(self.source),
                                 str(output or self.output)], capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode == 0, success, result.stdout + result.stderr)
        return json.loads(((output or self.output) / "report.json").read_bytes())

    def compiled(self, report, index=0):
        entry = report["maps"][index]
        raw = (self.output / entry["compiled"]).read_bytes()
        self.assertEqual(entry["sha256"], hashlib.sha256(raw).hexdigest())
        return json.loads(raw)

    def test_asymmetric_geometry_all_flip_combinations_and_nested_layers(self):
        gids = [1 | (bits << 29) for bits in range(8)]
        raw = struct.pack("<8I", *gids)
        tile_layer = {"id": 2, "type": "tilelayer", "width": 8, "height": 1, "encoding": "base64",
                      "compression": "gzip", "data": base64.b64encode(gzip.compress(raw)).decode()}
        objects = {"id": 3, "type": "objectgroup", "opacity": 0.5, "offsetx": 3, "objects": [
            {"id": 1, "type": "link", "point": True, "x": 8, "y": 9,
             "properties": [{"name": "target", "type": "object", "value": 2},
                            {"name": "custom", "type": "extension", "value": "raw"}]},
            {"id": 2, "class": "destination", "x": 5, "y": 6, "width": 8, "height": 6,
             "ellipse": True, "rotation": 90},
            {"id": 3, "x": 0, "y": 0, "polyline": [{"x": 1, "y": 2}, {"x": 2, "y": 5}],
             "rotation": 90},
            {"id": 4, "x": 10, "y": 20, "width": 16, "height": 8, "gid": 1,
             "rotation": 90},
        ]}
        group = {"id": 1, "type": "group", "offsetx": 5, "offsety": -2, "visible": False,
                 "opacity": 0.5, "layers": [tile_layer, objects, {"id": 4, "type": "imagelayer"}]}
        self.write_map("sample.tmj", [group])
        report = self.run_importer()
        self.assertEqual(report["errors"], [])
        artifact = self.compiled(report)
        self.assertEqual(artifact["objectReferences"], [{
            "at": "layer 3 object 1.properties.target", "targetId": 2, "targetAt": "layer 3 object 2",
        }])
        self.assertEqual(artifact["warnings"][0]["at"], "layer 3 object 1.properties.custom")
        tile, obj, image = artifact["layers"][0]["layers"]
        self.assertEqual(image["effective"], {"offset": [5, -2], "visible": False, "opacity": 0.5})
        self.assertEqual(obj["effective"], {"offset": [8, -2], "visible": False, "opacity": 0.25})
        self.assertEqual(artifact["counts"]["tileCollisionShapes"], 8)
        self.assertEqual(artifact["counts"]["objects.destination"], 1)
        cells = tile["cells"][0]["nonempty"]
        expected = [(2, 1), (1, -6), (2, 7), (1, 6), (14, 1), (7, -6), (14, 7), (7, 6)]
        for index, (cell, (x, y)) in enumerate(zip(cells, expected)):
            self.assertEqual(cell["tileCollision"][0]["points"][0], [5 + index * 16 + x, 6 + y])
        placed = [entry["geometry"] for entry in obj["objects"]]
        self.assertEqual(placed[0]["points"], [[16, 7]])
        self.assertEqual(placed[1], {"kind": "ellipse", "center": [10, 8], "u": [0, 4], "v": [-3, 0]})
        self.assertEqual(placed[2]["points"], [[6, -1], [3, 0]])
        self.assertEqual(placed[3]["corners"], [[26, 18], [26, 34], [18, 34], [18, 18]])
        self.assertEqual(artifact["dependencies"]["tiles/stone.svg"]["sha256"],
                         hashlib.sha256(self.image).hexdigest())
        other = self.root / "repeated"
        self.run_importer(output=other)
        for artifact_file in self.output.iterdir():
            self.assertEqual(artifact_file.read_bytes(), (other / artifact_file.name).read_bytes())

    def test_sparse_collection_negative_chunk_and_reserved_flag(self):
        self.write_map("chunked.tmj", [{"id": 1, "type": "tilelayer", "encoding": "base64",
            "compression": "zlib", "chunks": [{"x": -2, "y": -1, "width": 2, "height": 1,
                "data": base64.b64encode(zlib.compress(struct.pack("<2I", 0x1000000e, 0))).decode()}]}],
            width=0, height=0, infinite=True, tilesets=[
                {"firstgid": 1, "source": "tiles/stone.tsj"},
                {"firstgid": 10, "tilecount": 1, "tilewidth": 16, "tileheight": 8,
                 "tiles": [{"id": 4, "image": "tiles/stone.svg", "width": 16, "height": 8}]},
            ])
        self.write_map("csv.tmj", [{"id": 1, "type": "tilelayer", "width": 2, "height": 1,
                                   "encoding": "csv", "data": [0, 1]}])
        report = self.run_importer()
        self.assertEqual([entry["source"] for entry in report["maps"]], ["chunked.tmj", "csv.tmj"])
        tile = self.compiled(report)["layers"][0]["cells"][0]["nonempty"][0]
        self.assertEqual((tile["x"], tile["y"], tile["firstgid"], tile["localId"]), (-2, -1, 10, 4))
        self.assertEqual(tile["corners"][0], [-32, -8])
        self.assertTrue(tile["flags"]["hex120"])

    def test_reports_all_failed_maps_and_keeps_last_valid_index(self):
        self.write_map("good.tmj", [])
        self.run_importer()
        index = (self.output / "index.json").read_bytes()
        self.write_map("bad-ref.tmj", [{"id": 8, "type": "objectgroup", "objects": [{
            "id": 9, "properties": [{"name": "target", "type": "object", "value": 42}],
        }]}])
        self.write_map("bad-gid.tmj", [{"id": 4, "type": "tilelayer", "width": 1, "height": 1,
                                        "data": [2]}])
        self.write_map("bad-stream.tmj", [{"id": 12, "type": "tilelayer", "width": 1, "height": 1,
            "encoding": "base64", "compression": "gzip",
            "data": base64.b64encode(gzip.compress(bytes(10_000))).decode()}])
        self.write_map("missing-image.tmj", [{"id": 7, "type": "imagelayer", "image": "none.svg"}])
        self.write_map("missing-tileset.tmj", [], tilesets=[{"firstgid": 1, "source": "none.tsj"}])
        errors = self.run_importer(success=False)["errors"]
        self.assertEqual(len(errors), 5)
        self.assertIn("layer 4 cells (0,0) [0,0]: GID 2", errors[0]["error"])
        self.assertIn("layer 8 object 9.properties.target: unresolved object ID 42", errors[1]["error"])
        self.assertIn("oversized compressed stream", errors[2]["error"])
        self.assertIn("layer 7: missing dependency", errors[3]["error"])
        self.assertIn("tileset 1: missing dependency", errors[4]["error"])
        self.assertEqual((self.output / "index.json").read_bytes(), index)

    def test_directed_portal_edges_require_a_valid_imported_destination(self):
        self.write_map("source.tmj", [{"id": 1, "type": "objectgroup", "objects": [{
            "id": 10, "x": 4, "y": 12, "point": True, "type": "portal",
            "properties": [{"name": "destinationMap", "type": "file", "value": "target.tmj"},
                           {"name": "destinationId", "type": "int", "value": 77}],
        }]}])
        self.write_map("target.tmj", [{"id": 3, "type": "objectgroup", "objects": [{
            "id": 77, "point": True, "x": 18, "y": 42,
        }]}])
        report = self.run_importer()
        self.assertEqual(report["portals"], [{"source": "source.tmj", "sourceId": 10,
                         "at": "layer 1 object 10", "target": "target.tmj", "targetId": 77,
                         "targetAt": "layer 3 object 77"}])
        self.write_map("target.tmj", [])
        report = self.run_importer(success=False)
        self.assertIn("layer 1 object 10: unresolved portal target.tmj object 77", report["errors"][0]["error"])


if __name__ == "__main__":
    unittest.main()
