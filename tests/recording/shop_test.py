"""Shop readers preserve boundaries in fixtures consumed by the original Wasm."""

import json
from pathlib import Path
import unittest

from tools.recording.commands import command_records
from tools.recording.entities import read_value, sparse_record
from tools.recording.profile import read_profile
from tools.recording.protocol import DecodeError, Reader
from tools.recording.versions import CURRENT


ROOT = Path(__file__).resolve().parents[2]
RUNTIME = json.loads((ROOT / 'docs/protocol/shop-runtime-52618cae.json').read_text())
SAMPLES = {sample['name']: sample for sample in RUNTIME['samples']}


class ShopTests(unittest.TestCase):
    def test_ten_offers_leave_the_following_rotation_deadline_aligned(self):
        sample = SAMPLES['world-shop']
        data = bytes.fromhex(sample['recordHex'])
        row = sparse_record(data, 0, build=CURRENT)
        self.assertNotIn('error', row)
        self.assertEqual(row['endOffset'], len(data))
        expected = [dict(zip(('type', 'rarity', 'discount'), sample['offers'][i:i + 3]))
                    for i in range(0, 30, 3)]
        self.assertEqual(row['namedFields']['shop_offers'], expected)
        self.assertEqual(row['namedFields']['shop_next_rotation'], sample['deadline'])
        with self.assertRaises(DecodeError):
            read_value(Reader(data[7:35]), 'shop_offers')

    def test_native_locked_and_unlocked_profile_fixtures(self):
        for name in ('locked', 'unlocked'):
            sample = SAMPLES[name]
            data = bytes.fromhex(sample['profileHex'])
            profile = read_profile(data, CURRENT)
            self.assertTrue(profile['complete'], profile)
            self.assertEqual(profile['endOffset'], len(data))
            self.assertEqual(profile['stars'], sample['stars'])
            self.assertEqual(profile['experience'], 987654321)
            extension = next(row for row in profile['extensions'] if row.get('name') == 'locked_shop')
            self.assertEqual(extension['value']['locked'], sample['locked'])
            if sample['locked']:
                self.assertEqual(len(extension['value']['offers']), 10)
            else:
                self.assertNotIn('offers', extension['value'])

    def test_purchase_and_lock_requests_keep_next_command_boundary(self):
        data = bytes([1, CURRENT.client_commands['buy_shop_petal'], 118, 7, 3,
                      2, CURRENT.client_commands['lock_shop'], 1,
                      3, CURRENT.client_commands['initialize']])
        result = command_records(data, CURRENT, 'client-to-server')
        self.assertTrue(result['complete'], result)
        self.assertEqual([row['values'] for row in result['records']],
                         [[{'type': 118, 'rarity': 7}, 3], [1], []])
        self.assertEqual(result['endOffset'], len(data))


if __name__ == '__main__':
    unittest.main()
