import json
from pathlib import Path
import unittest

from tools.recording.audit.drop_layout import drop_full
from tools.recording.entities import _following_header, sparse_record
from tools.recording.protocol import DecodeError
from tools.recording.versions import NOV30


ROOT = Path(__file__).resolve().parents[2]
REPORT = json.loads((ROOT / 'docs/protocol/evidence/drop-layout.json').read_text())


class DropLayoutTest(unittest.TestCase):
    def test_original_full_records_and_polygon(self):
        for case in REPORT['captures']['Garden']['layout']:
            positions = set()
            for birth in case['births']:
                data = bytes.fromhex(birth['raw']) + bytes(4)
                decoded = drop_full(data, 0)
                for field in ('h', 'x', 'y', 'type', 'rarity', 'count'):
                    self.assertEqual(decoded[field], birth[field])
                self.assertEqual(decoded['radius'], 35)
                self.assertTrue(decoded['arriving'])
                positions.add((decoded['x'], decoded['y']))
                with self.assertRaises(DecodeError):
                    drop_full(data[:-1], 0)
            self.assertEqual(len(positions), 1)
            for radius in case['radii']:
                self.assertAlmostEqual(radius, 75, delta=.1)
            expected = 150 if len(case['births']) == 2 else 75 * 3 ** .5
            for distance in case['pairDistances']:
                self.assertAlmostEqual(distance, expected, delta=.2)

    def test_original_stack_count_sparse_record(self):
        sample = REPORT['captures']['Ant-Hell-2']['countDeltaSample']
        data = bytes.fromhex(sample['raw']) + bytes(4)
        row = sparse_record(data, 0, {59: 'loot_descriptor', 60: 'B', 61: 'varuint'}, NOV30)
        self.assertNotIn('error', row)
        _following_header(data, row['endOffset'], NOV30)
        self.assertEqual(row['handle'], sample['h'])
        self.assertEqual(row['fields']['61'], 2)

    def test_merge_keeps_quantity_and_uses_native_collection(self):
        witnesses = REPORT['captures']['Ant-Hell-2']['mergeWitnesses']
        self.assertGreaterEqual(len(witnesses), 3)
        for merge in witnesses:
            before, after = merge['before'], merge['after']
            donor = merge['donorBefore']
            self.assertEqual((before['type'], before['rarity']),
                             (donor['type'], donor['rarity']))
            self.assertEqual(before['count'] + donor['count'], after['count'])
            self.assertEqual(merge['donorAfter']['collected'], 1)
            self.assertEqual(after['collected'], 0)
            self.assertLess(merge['distanceBefore'], 150)


if __name__ == '__main__':
    unittest.main()
