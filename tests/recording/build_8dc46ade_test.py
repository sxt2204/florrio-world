"""Independent wire witnesses for the December 7 afternoon client update."""
import struct
import unittest

from tools.recording.audit.sewers_wire import world_commands
from tools.recording.entities import full_record, scan_records, sparse_record, world_header
from tools.recording.protocol import DecodeError, Reader, unpack_server
from tools.recording.versions import get_version

BUILD = get_version('8dc46ade67d906996cddb2913fa0dda2966e98be')
PREVIOUS = get_version('c9b02d71bd011d0b9e33907249e177901f06351b')


def vu(value):
    data = bytearray()
    while value > 127:
        data.append((value & 127) | 128)
        value >>= 7
    return bytes(data + bytes([value]))


def wire_u32(value):
    return struct.pack('<I', ((value << 17) | (value >> 15)) & 0xffffffff)


class Build8dc46adeTests(unittest.TestCase):
    def test_full_geometry_list_mask_arrival_and_extended_modes(self):
        # f1455/f2594/f454: radius1, transform7, X before parent and Y after angle.
        body = struct.pack('<fBf', 22.5, 3, -41.25) + wire_u32(32771) + struct.pack('<Hf', 54321, 102.5)
        for listed in (False, True):
            for arriving in (False, True):
                for extended in (False, True):
                    flags = 32 | (0 if listed else 4) | (64 if arriving else 0) | (16 if extended else 0)
                    components = b'\x00\x07\x01' if listed else struct.pack('<I', 65)
                    data = wire_u32(32769) + bytes([237 ^ flags]) + components + body
                    row = full_record(data, 0, BUILD)
                    self.assertEqual(row['componentMask'], 65)
                    self.assertEqual((row['radius'], row['radiusByte']), (22.5, 3))
                    self.assertEqual((row['parent'], row['x'], row['y'], row['angle']),
                                     (32771, -41.25, 102.5, 54321))
                    self.assertEqual(row['endOffset'], len(data))
                    with self.assertRaises(DecodeError):
                        full_record(data, 0, PREVIOUS)

    def test_unreviewed_compound_full_is_rejected(self):
        self.assertEqual(BUILD.full_masks, frozenset([65]))
        for mask in (33, 64, 67, 134217821):
            data = wire_u32(32769) + struct.pack('<BI', 237 ^ 32 ^ 4, mask) + bytes(100)
            with self.assertRaisesRegex(DecodeError, 'unknown full component bitmask'):
                full_record(data, 0, BUILD)

    def test_all_47_sparse_boundaries_and_distinct_semantic_roles(self):
        f = lambda value: struct.pack('<f', value)
        payloads = {
            1: f(26.5), 3: bytes([2]), 4: bytes([225]), 5: bytes([65]),
            6: bytes([118, 9]), 7: bytes([1]), 8: bytes([219]),
            9: bytes([0]) + wire_u32(11) + bytes([3]) + wire_u32(33) + bytes([1]),
            10: bytes([17]), 11: vu(200), 12: vu(300), 13: bytes([3]),
            14: bytes([16]), 15: bytes([8]), 17: bytes([50]), 19: vu(13000),
            26: bytes(range(14)), 28: bytes.fromhex('00030105760901'),
            29: f(101.25), 31: struct.pack('<H', 55555), 32: f(-50.5),
            44: bytes([7]), 45: bytes([17, 99, 235]), 46: struct.pack('<d', 12345.67),
            48: struct.pack('<d', 1796515200), 51: b'metadata\0',
            52: 'Probe中文\0'.encode(), 55: f(4.75), 56: wire_u32(32769), 57: f(2.5),
            60: bytes([4]), 62: bytes([2, 0]), 63: f(-20.125), 65: wire_u32(42),
            68: bytes([84, 7]), 69: bytes([3]), 70: vu(200), 71: bytes([1]),
            79: struct.pack('<H', 0x2a3), 81: bytes.fromhex('000102000f0a01'),
            89: vu(50), 90: bytes([0, 118, 3]), 91: bytes([1]), 92: vu(1) + vu(123456),
            100: bytes([3]), 101: wire_u32(400), 102: wire_u32(500),
        }
        self.assertEqual(set(payloads), {identity for identity, _ in BUILD.entity_fields.values()})
        data, previous = wire_u32(32769) + bytes([237, 1]), 0
        for field, payload in sorted(payloads.items()):
            data += vu((field - previous) ^ 1) + payload
            previous = field
        data += b'\x01'
        row = sparse_record(data, 0, build=BUILD)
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
        self.assertEqual(values['projectile_type'], 200)  # Wire varuint, despite native u8 storage.
        self.assertEqual(values['slot_petals'], {'1': 11, '3': 33})

    def test_original_wasm_nonzero_deletion_witness_and_padding(self):
        # Unmodified packet from original f1455 execution, distinct reserved bytes.
        packet = bytes.fromhex('010102000d015a6b010004008c7d00000000000000000000')
        header = world_header(packet, BUILD)
        self.assertEqual(header['deleted'], [32770])
        self.assertEqual(header['skipBytes'], [90, 107, 140, 125])
        self.assertEqual((header['entityOffset'], header['entityEndOffset'], header['commandOffset']),
                         (14, 18, 20))
        self.assertNotEqual(world_header(packet, PREVIOUS)['deleted'], [32770])

    def test_original_wasm_mask_and_skip_component_list_witnesses(self):
        packet = bytes.fromhex('010101002500000000000100020089410000000000cc41030060e4c30000000000000080f64200000000000000000000')
        header, records = scan_records(packet, handles=[32769], build=BUILD)
        self.assertEqual(header['blockBytes'], 37)
        self.assertEqual(len(records), 1)
        self.assertEqual((records[0]['componentMask'], records[0]['x'], records[0]['y']),
                         (65, -456.75, 123.25))
        packet = bytes.fromhex('0101020011000000000001000200e505cf0100000000000000000000')
        _, records = scan_records(packet, handles=[32769], build=BUILD)
        self.assertEqual(records[0]['fields'], {'4': 207})
        self.assertNotIn('components', records[0])

    def test_typed_integer_does_not_rotate_raw_masks_or_physical_lengths(self):
        reader = Reader(wire_u32(0x12345678) + struct.pack('<If', 65, 1.25), build=BUILD)
        self.assertEqual(reader.number('I'), 0x12345678)
        self.assertEqual(reader.raw_u32(), 65)
        self.assertEqual(reader.number('f'), 1.25)
        self.assertEqual(unpack_server(b'\x02\x01\x00\x00\x00\x10\x04'), (b'\x04', 1))

    def test_world_command_offset_and_explicit_warp_branch(self):
        prefix = bytes([1, 1, 75, 0, 9]) + bytes(9) + bytes(2)
        for opcode, expected in [(78, 'warp_start'), (47, 'combat_number'), (0, None)]:
            payload = wire_u32(0x8093) + struct.pack('<Bf', 0, 10) if opcode == 47 else b''
            packet = prefix + bytes([76, opcode]) + payload + bytes(4)
            header = world_header(packet, BUILD)
            self.assertEqual((header['entityEndOffset'], header['commandOffset']), (14, 16))
            frame = dict(sequence=1, connection='fixture', relativeMs=0,
                         buildHash=BUILD.build_hash, logical=packet, world=header)
            command, = world_commands(frame)
            self.assertEqual(command['commandName'], expected)
            if opcode == 0:
                self.assertEqual(command['stopped'], 'unknown command length')
            if opcode == 47:
                self.assertEqual((command['handle'], command['amount']), (0x8093, 10))


if __name__ == '__main__':
    unittest.main()
