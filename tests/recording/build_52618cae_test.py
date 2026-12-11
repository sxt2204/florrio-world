"""Independent wire witnesses for the December 7 evening client update."""
import struct
import unittest

from tools.recording.audit.sewers_wire import world_commands
from tools.recording.entities import full_record, read_value, scan_records, sparse_record, world_header
from tools.recording.protocol import DecodeError, Reader, unpack_server
from tools.recording.versions import get_version

BUILD = get_version('52618caec8c835bda88ce34c17aa6214ef3f7f84')
PREVIOUS = get_version('8dc46ade67d906996cddb2913fa0dda2966e98be')


def vu(value):
    data = bytearray()
    while value > 127:
        data.append((value & 127) | 128)
        value >>= 7
    return bytes(data + bytes([value]))


def wire_u32(value):
    return struct.pack('<I', ((value << 17) | (value >> 15)) & 0xffffffff)


class Build52618caeTests(unittest.TestCase):
    def test_full_geometry_list_mask_arrival_and_extended_modes(self):
        # f1568/f2372: radius4, transform7, flags before radius, y before parent.
        body = (bytes([3]) + struct.pack('<fff', 22.5, -41.25, 102.5)
                + wire_u32(32771) + struct.pack('<H', 54321))
        for listed in (False, True):
            for arriving in (False, True):
                for extended in (False, True):
                    flags = 1 | (0 if listed else 16) | (128 if arriving else 0) | (2 if extended else 0)
                    components = b'\x05\x02\x01' if listed else struct.pack('<I', 72)
                    data = wire_u32(32769) + bytes([203 ^ flags]) + components + body
                    row = full_record(data, 0, BUILD)
                    self.assertEqual(row['componentMask'], 72)
                    self.assertEqual((row['radius'], row['radiusByte']), (22.5, 3))
                    self.assertEqual((row['parent'], row['x'], row['y'], row['angle']),
                                     (32771, -41.25, 102.5, 54321))
                    self.assertEqual(row['endOffset'], len(data))
                    with self.assertRaises(DecodeError):
                        full_record(data, 0, PREVIOUS)

    def test_unreviewed_compound_full_is_rejected(self):
        self.assertEqual(BUILD.full_masks, frozenset([72]))
        for mask in (65, 33, 96, 134217800):
            data = wire_u32(32769) + struct.pack('<BI', 203 ^ 1 ^ 16, mask) + bytes(100)
            with self.assertRaisesRegex(DecodeError, 'unknown full component bitmask'):
                full_record(data, 0, BUILD)

    def test_all_47_sparse_boundaries_and_distinct_semantic_roles(self):
        f = lambda value: struct.pack('<f', value)
        payloads = {
            'health_flags': bytes([2]), 'health': bytes([225]), 'shield': bytes([65]),
            'gaze': bytes([50]), 'flower_flags': vu(13000),
            'talents': bytes(range(14)), 'equipment': bytes.fromhex('00030105760901'),
            'petal_flags': bytes([1]), 'petal_descriptor': bytes([118, 9]),
            'radius': f(26.5), 'slot_counter': vu(300), 'slot_recharge': vu(200),
            'slot_health': bytes([219]), 'slot_index': bytes([17]),
            'slot_flags': bytes([3]), 'slot_petals': bytes([0]) + wire_u32(11) + bytes([3]) + wire_u32(33) + bytes([1]),
            'render_layer': bytes([16]), 'render_flags': bytes([8]),
            'position_x': f(101.25), 'position_y': f(-50.5), 'angle': struct.pack('<H', 55555),
            'loot_flags': bytes([1]), 'loot_descriptor': bytes([0, 118, 3]), 'loot_count': vu(50),
            'web_flags': bytes([3]), 'map_resource': vu(1) + vu(123456),
            'view_follow': wire_u32(32769), 'death_source': bytes([2, 0]),
            'camera_x': f(4.75), 'camera_y': f(-20.125), 'view_zoom': f(2.5), 'view_flags': bytes([4]),
            'effect_flags': struct.pack('<H', 0x2a3), 'status_labels': bytes.fromhex('000102000f0a01'),
            'name_metadata': b'metadata\0', 'name': 'Probe中文\0'.encode(),
            'mob_state': bytes([7]), 'mob_descriptor': bytes([84, 7]), 'mob_flags': bytes([3]),
            'portal_color': bytes([17, 99, 235]),
            'projectile_type': vu(200), 'projectile_flags': bytes([1]),
            'monotonic_milliseconds': struct.pack('<d', 12345.67),
            'unix_seconds': struct.pack('<d', 1796515200),
            'attached_source': wire_u32(400), 'petal_owner': wire_u32(500),
            'segment_leader': wire_u32(42),
        }
        self.assertEqual({name: BUILD.entity_fields[name][0] for name in
                          ('health', 'shield', 'health_flags', 'web_flags', 'mob_state',
                           'name', 'name_metadata', 'unix_seconds', 'monotonic_milliseconds')},
                         {'health': 1, 'shield': 2, 'health_flags': 3, 'web_flags': 60,
                          'mob_state': 38, 'name': 58, 'name_metadata': 59, 'unix_seconds': 92,
                          'monotonic_milliseconds': 94})
        self.assertEqual(len(payloads), 47)
        self.assertTrue(set(payloads).issubset(BUILD.entity_fields))
        data, previous = wire_u32(32769) + bytes([203, 1]), 0
        fields = {name: BUILD.entity_fields[name] for name in payloads}
        for name, (identity, _) in sorted(fields.items(), key=lambda item: item[1][0]):
            data += vu((identity - previous) ^ 1) + payloads[name]
            previous = identity
        data += b'\x01'
        row = sparse_record(data, 0, build=BUILD)
        self.assertNotIn('error', row)
        self.assertEqual(row['endOffset'], len(data))
        values = {name: row['fields'][str(identity)] for name, (identity, _) in fields.items()}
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

    def test_social_arrays_use_index_deltas_and_bounded_four_or_hundred_slots(self):
        # The original reader probe independently updates and clears both end
        # slots. Zero strings/handles/flags must survive as explicit removals.
        for kind, capacity, first, last, expected in [
                ('indexed_strings100', 100, '花🌻\0'.encode(), b'\0', '花🌻'),
                ('indexed_u32_100', 100, wire_u32(0x12345678), wire_u32(0), 0x12345678),
                ('indexed_u8_100', 100, b'\x23', b'\0', 35),
                ('indexed_varuint100', 100, vu(65535), vu(0), 65535),
                ('indexed_strings4', 4, '花🌻\0'.encode(), b'\0', '花🌻'),
                ('indexed_u32_4', 4, wire_u32(32769), wire_u32(0), 32769),
                ('indexed_u8_4', 4, b'\x01', b'\0', 1)]:
            packet = b'\0' + first + vu((capacity - 1) ^ 1) + last + b'\x01'
            reader = Reader(packet, build=BUILD)
            values = read_value(reader, kind)
            self.assertEqual(values['1'], expected)
            self.assertEqual(values[str(capacity)], '' if 'strings' in kind else 0)
            self.assertEqual(reader.offset, len(packet))
            with self.assertRaisesRegex(DecodeError, 'social array index'):
                read_value(Reader(vu((capacity + 1) ^ 1) + first + b'\x01', build=BUILD), kind)

    def test_snapshot_prefixes_and_original_deletion_padding(self):
        # One named handle, distinct reserved bytes, single-byte prefixes.
        packet = bytes.fromhex('01 01 02 00 0b 01 5a 01 00 04 00 8c 00 00 00 00 00 00 00 00 00 00')
        header = world_header(packet, BUILD)
        self.assertEqual(header['deleted'], [32770])
        self.assertEqual(header['skipBytes'], [90, 140])
        self.assertEqual((header['entityOffset'], header['entityEndOffset'], header['commandOffset']),
                         (12, 16, 18))
        self.assertEqual(BUILD.transport['snapshot_deletion_prefix_bytes'], 1)
        self.assertEqual(BUILD.transport['snapshot_entity_prefix_bytes'], 1)
        self.assertEqual(BUILD.transport['snapshot_trailer_bytes'], 2)

    def test_original_wasm_mask_and_skip_component_list_witnesses(self):
        self.assertEqual(BUILD.header_xor, 203)
        packet = wire_u32(32769) + bytes([203, 1])
        row = sparse_record(packet + vu(28) + struct.pack('<f', 1.25) + b'\x01', 0, build=BUILD)
        self.assertEqual(row['fields'], {'29': 1.25})

    def test_typed_integer_does_not_rotate_raw_masks_or_physical_lengths(self):
        reader = Reader(wire_u32(0x12345678) + struct.pack('<If', 72, 1.25), build=BUILD)
        self.assertEqual(reader.number('I'), 0x12345678)
        self.assertEqual(reader.raw_u32(), 72)
        self.assertEqual(reader.number('f'), 1.25)
        self.assertEqual(unpack_server(b'\x02\x01\x00\x00\x00\x10\x04'), (b'\x04', 1))

    def test_world_command_offset_and_explicit_warp_branch(self):
        prefix = bytes([1, 1, 75, 0, 7]) + bytes(7) + bytes(2)
        for opcode, expected in [(10, 'warp_start'), (5, 'combat_number'), (0, None)]:
            payload = wire_u32(0x8093) + struct.pack('<Bf', 0, 10) if opcode == 5 else b''
            packet = prefix + bytes([76, opcode]) + payload + bytes(4)
            header = world_header(packet, BUILD)
            self.assertEqual((header['entityEndOffset'], header['commandOffset']), (12, 14))
            frame = dict(sequence=1, connection='fixture', relativeMs=0,
                         buildHash=BUILD.build_hash, logical=packet, world=header)
            command, = world_commands(frame)
            self.assertEqual(command['commandName'], expected)
            if opcode == 0:
                self.assertEqual(command['stopped'], 'unknown command length')
            if opcode == 5:
                self.assertEqual((command['handle'], command['amount']), (0x8093, 10))


if __name__ == '__main__':
    unittest.main()
