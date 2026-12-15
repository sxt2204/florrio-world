"""Native NPC result boundaries include booleans interleaved with byte reads."""

import json
from pathlib import Path
import unittest

from tools.recording.commands import command_records
from tools.recording.specification import recording_spec
from tools.recording.versions import CURRENT


ROOT = Path(__file__).resolve().parents[2]


class NpcCommandTests(unittest.TestCase):
    def test_native_mixed_results_keep_following_command_headers_aligned(self):
        # Payloads are independently consumed by the original Wasm probe.
        payloads = (
            (23, b'\x01', [True]),
            (25, b'\x00', [False]),
            (74, b'\x01', [True]),
            (34, b'\x01\x13\x09\x96\x01', [True, 19, 9, 150]),
            (98, b'\x96\x01\x76\x07\x01', [150, {'type': 118, 'rarity': 7}, True]),
        )
        body = b''.join(bytes([sequence, command]) + payload
                        for sequence, (command, payload, _) in enumerate(payloads, 1))
        result = command_records(body, CURRENT, 'server-to-client')
        self.assertTrue(result['complete'], result)
        self.assertEqual(result['endOffset'], len(body))
        self.assertEqual([row['values'] for row in result['records']],
                         [expected for _, _, expected in payloads])
        for previous, following in zip(result['records'], result['records'][1:]):
            self.assertEqual(previous['endOffset'], following['offset'])

    def test_consecutive_packed_bits_share_bytes_until_byte_read(self):
        raw = json.loads((ROOT / 'protocol/builds/52618cae.json').read_text())
        raw['transport']['server_compressed'] = 2
        raw['serverCommands']['packed_example'] = 126
        raw['serverPayloads']['packed_example'] = [
            'packed_bool', 'packed_bool', 'packed_bool', 'B', 'packed_bool',
        ]
        spec = recording_spec(raw)
        result = command_records(b'\x01\x7e\x05\x96\x02\x02\x19\x01',
                                 spec, 'server-to-client')
        self.assertTrue(result['complete'], result)
        self.assertEqual(result['records'][0]['values'], [True, False, True, 150, False])
        self.assertEqual(result['records'][1]['values'], [True])

    def test_truncated_packed_result_stops_before_next_record(self):
        result = command_records(b'\x01\x22\x01\x13', CURRENT, 'server-to-client')
        self.assertFalse(result['complete'])
        self.assertEqual(len(result['records']), 1)
        self.assertIn('truncated', result['records'][0]['error'])
        self.assertEqual(result['opaqueTailOffset'], 0)


if __name__ == '__main__':
    unittest.main()
