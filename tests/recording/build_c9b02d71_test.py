"""Independent witnesses from the c9b02d71 original decoder, not C++ writers."""
import struct
import unittest

from tools.recording.audit.sewers_wire import world_commands
from tools.recording.entities import full_record, sparse_record, world_header, scan_records
from tools.recording.protocol import DecodeError, Reader, unpack_server
from tools.recording.versions import get_version

BUILD = get_version('c9b02d71bd011d0b9e33907249e177901f06351b')
PREVIOUS = get_version('4b854d78ea869acd61008ade02181ecdd4f72866')


def vu(value):
    data = bytearray()
    while value > 127:
        data.append((value & 127) | 128)
        value >>= 7
    return bytes(data + bytes([value]))


def wire_u32(value):
    # Independent original typed-I witness: ROTL17 before little-endian bytes.
    return struct.pack('<I', ((value << 17) | (value >> 15)) & 0xffffffff)


class BuildC9b02d71Tests(unittest.TestCase):
    def test_full_original_member_order_and_header_modes(self):
        # f1411: radius1 consumes f32 then flags; transform6 consumes
        # y27, parent28, angle29, x30. Distinct x/y and parent expose swaps.
        body = struct.pack('<fBf', 22.5, 3, 102.5) + wire_u32(32771) + struct.pack('<Hf', 54321, -41.25)
        for listed in (False, True):
            for arriving in (False, True):
                for extended in (False, True):
                    flags = 32 | (0 if listed else 8) | (64 if arriving else 0) | (4 if extended else 0)
                    components = b'\x00\x04\x01' if listed else struct.pack('<I', 33)
                    data = wire_u32(32769) + bytes([243 ^ flags]) + components + body
                    row = full_record(data, 0, BUILD)
                    self.assertEqual(row['handle'], 32769)
                    self.assertEqual((row['radius'], row['radiusByte']), (22.5, 3))
                    self.assertEqual((row['parent'], row['x'], row['y'], row['angle']),
                                     (32771, -41.25, 102.5, 54321))
                    self.assertEqual(row['radiusOffset'], 5 + len(components))
                    self.assertEqual(row['endOffset'], len(data))
                    self.assertEqual(row['flags'], flags)
                    with self.assertRaises(DecodeError):
                        full_record(data, 0, PREVIOUS)

    def test_compound_layout_is_explicitly_rejected(self):
        self.assertEqual(BUILD.full_masks, frozenset([33]))
        for mask in (32, 9, 35, 134217821):
            data = wire_u32(32769) + struct.pack('<BI', 243 ^ 32 ^ 8, mask) + bytes(100)
            with self.assertRaisesRegex(DecodeError, 'unknown full component bitmask'):
                full_record(data, 0, BUILD)

    def test_all_named_sparse_boundaries_and_independent_semantic_roles(self):
        f = lambda v: struct.pack('<f', v)
        u32 = wire_u32
        payloads = {
            1: f(26.5), 3: bytes([16]), 4: bytes([8]), 5: bytes([3]), 6: vu(200),
            7: bytes([0]) + u32(11) + bytes([3]) + u32(33) + bytes([1]),
            8: bytes([219]), 9: bytes([17]), 10: vu(300), 11: bytes([50]),
            13: vu(13000), 17: bytes(range(14)), 18: bytes.fromhex('00030105760901'),
            24: bytes([2]), 25: bytes([225]), 26: bytes([65]), 27: f(-50.5),
            29: struct.pack('<H', 55555), 30: f(101.25), 31: bytes([1]), 32: bytes([118, 9]),
            33: bytes([7]), 34: struct.pack('<H', 0x2a3), 36: bytes.fromhex('000102000f0a01'),
            45: f(-20.125), 46: bytes([2, 0]), 47: bytes([4]), 49: f(2.5),
            50: f(4.75), 52: u32(32769), 53: u32(42), 56: struct.pack('<d', 12345.67),
            57: struct.pack('<d', 1796515200), 59: bytes([3]), 62: bytes([84, 7]),
            63: bytes([3]), 65: vu(50), 66: bytes([0, 118, 3]), 67: bytes([1]),
            91: bytes([17, 99, 235]), 92: 'Probe中文\0'.encode(), 93: b'metadata\0',
            94: vu(200), 95: bytes([1]), 98: u32(400), 99: u32(500),
            101: vu(1) + vu(123456),
        }
        self.assertEqual(set(payloads), {identity for identity, _ in BUILD.entity_fields.values()})
        data, previous = wire_u32(32769) + bytes([243, 1]), 0
        for field, payload in sorted(payloads.items()):
            data += vu((field - previous) ^ 1) + payload
            previous = field
        data += b'\x01'
        row = sparse_record(data, 0, build=BUILD)
        self.assertEqual(row['handle'], 32769)
        self.assertNotIn('error', row)
        self.assertEqual(row['endOffset'], len(data))
        values = {name: row['fields'][str(identity)] for name, (identity, _) in BUILD.entity_fields.items()}
        for names, expected in [
            (('position_x', 'position_y'), (101.25, -50.5)),
            (('camera_x', 'camera_y'), (4.75, -20.125)),
            (('render_layer', 'render_flags'), (16, 8)),
            (('health', 'shield', 'health_flags'), (225, 65, 2)),
            (('slot_index', 'slot_health', 'slot_recharge'), (17, 219, 200)),
            (('attached_source', 'petal_owner'), (400, 500)),
            (('mob_state', 'web_flags'), (7, 3)),
            (('name', 'name_metadata'), ('Probe中文', 'metadata')),
            (('monotonic_milliseconds', 'unix_seconds'), (12345.67, 1796515200)),
        ]:
            self.assertEqual(tuple(values[name] for name in names), expected)
        self.assertEqual(values['projectile_type'], 200)
        self.assertEqual(values['slot_petals'], {'1': 11, '3': 33})

    def test_typed_u32_rotation_preserves_raw_masks_floats_and_physical_lengths(self):
        reader = Reader(wire_u32(0x12345678) + struct.pack('<If', 33, 1.25), build=BUILD)
        self.assertEqual(reader.number('I'), 0x12345678)
        self.assertEqual(reader.raw_u32(), 33)
        self.assertEqual(reader.number('f'), 1.25)
        # Literal-only LZ4 wrapper length is a physical raw-u32 blob.
        self.assertEqual(unpack_server(b'\x02\x01\x00\x00\x00\x10\x04'), (b'\x04', 1))
        record = wire_u32(32769) + bytes([243, 1, 10, 27, 1])
        block = bytes([1, 0]) + wire_u32(65537) + bytes(2) + record + bytes(4)
        frame = bytes([1, 0, 12, 0]) + vu(len(block)) + block + bytes(6)
        header, records = scan_records(frame, handles=[32769], build=BUILD)
        self.assertEqual(header['deleted'], [65537])
        self.assertEqual(header['entityOffset'], 13)
        self.assertEqual(header['skipBytes'], [0, 0, 0])
        self.assertEqual(len(records), 1)
        self.assertEqual((records[0]['handle'], records[0]['fields']['11']), (32769, 27))

    def test_snapshot_keeps_two_separators_outside_the_entity_block(self):
        prefix = bytes([1, 1, 75, 0, 8]) + bytes(8)
        command = bytes([76, 53]) + wire_u32(0x8093) + struct.pack('<Bf', 0, 10)
        data = prefix + bytes(2) + command + bytes(4)
        header = world_header(data, BUILD)
        self.assertEqual((header['entityEndOffset'], header['commandOffset']), (13, 15))
        frame = dict(sequence=1, connection='fixture', relativeMs=0,
                     buildHash=BUILD.build_hash, logical=data, world=header)
        commands = world_commands(frame)
        self.assertEqual(len(commands), 1)
        self.assertEqual((commands[0]['commandName'], commands[0]['handle'], commands[0]['amount']),
                         ('combat_number', 0x8093, 10))


if __name__ == '__main__':
    unittest.main()
