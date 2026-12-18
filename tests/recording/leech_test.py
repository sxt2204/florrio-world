import json
import math
from pathlib import Path
import unittest

from tools.recording.audit.sewers_wire import sparse_with_extra
from tools.recording.entities import full_record
from tools.recording.versions import DEC04

ROOT = Path(__file__).resolve().parents[2]


class LeechRecordingTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.fixture = json.loads((ROOT / "docs/protocol/evidence/"
                                 "leech-ocean2-attachment.json").read_text())

    def test_original_epic_identity_and_initial_link(self):
        sample = self.fixture["identities"][0]
        data = bytes.fromhex(sample["recordHex"]) + bytes(4)
        row = full_record(data, 0, DEC04)
        self.assertEqual(row["handle"], 5673522)
        self.assertEqual(row["mob"]["type"], 34)
        self.assertEqual(row["mob"]["rarity"], 3)
        self.assertEqual(row["radius"], 19)
        self.assertEqual(row["segmentLeader"], 0)
        self.assertEqual(row["attachedSource"], 0)
        self.assertEqual(row["endOffset"], len(data) - 4)

    def test_native_link_to_flower_without_attachment_component(self):
        linked = []
        for sample in self.fixture["samples"]:
            for key in ("head", "flower"):
                encoded = bytes.fromhex(sample[key]["recordHex"])
                row = sparse_with_extra(encoded, 0, DEC04)
                self.assertNotIn("error", row)
                self.assertEqual(row["endOffset"], len(encoded))
                self.assertEqual(row["fields"], sample[key]["fields"])
            head = sample["head"]["fields"]
            if "87" not in head:
                continue
            linked.append(sample)
            self.assertEqual(head["87"], sample["flower"]["handle"])
            self.assertNotIn("43", head)
            self.assertNotIn("44", head)
            self.assertAlmostEqual(sample["centerDistance"], 19 + 25, delta=.003)
            self.assertLess(abs(sample["facingErrorRadians"]), 2 * math.tau / 65536)
            # Death and linking coincide: never present this as an isolated live-attach test.
            self.assertEqual(head["11"], 0)
            self.assertEqual(head["28"], 1)
            self.assertEqual(sample["bodyZeroHealthCount"], 10)
            self.assertEqual(sample["bodyRenderFlags"], [1])
        self.assertEqual(len(linked), 5)

    def test_equal_radius_segment_spacing(self):
        self.assertEqual(self.fixture["inventory"], dict(heads=30, bodies=300))
        for values in self.fixture["bodyCenterDistanceOverRadius"].values():
            self.assertAlmostEqual(values["median"], 2, delta=.001)
            self.assertGreaterEqual(values["withinOnePercentOfTwo"] / values["samples"], .9)


if __name__ == "__main__":
    unittest.main()
