import json
from pathlib import Path
import struct
import tempfile
import unittest

from tools.recording.audit.summon_contacts import (
    contact_audit, current_extended_full, known_flower_prefix, sanitize)
from tools.recording.specification import recording_spec
from tools.recording.versions import DEC04, NOV30

ROOT = Path(__file__).resolve().parents[2]


def vu(value):
    result = bytearray()
    while value > 127:
        result.append((value & 127) | 128)
        value >>= 7
    return bytes(result + bytes([value]))


def wire_handle(value):
    return struct.pack('<I', ((value << 17) | (value >> 15)) & 0xffffffff)


class SummonContactsTests(unittest.TestCase):
    def test_body_links_are_inventoried_without_entering_summon_contacts(self):
        rows = [
            dict(handle=handle, full=True, flags=1, offset=10, endOffset=20,
                 radius=10, parent=32779, x=x, y=0, health=255, renderFlags=0,
                 mob={'type': kind, 'rarity': 2}, mobFlags=0, petalOwner=owner,
                 attachedSource=0, fields={})
            for handle, kind, owner, x in
            ((1, 14, 32806, 0), (2, 15, 1, 0), (3, 80, 32806, 100), (4, 81, 3, 100))
        ]
        frame = dict(sequence=1, connection='c', relativeMs=0, buildHash=NOV30.build_hash,
                     shard='fixture', epoch=1, tick=100, deleted=[], rows=rows)
        with tempfile.TemporaryDirectory() as directory:
            cache = Path(directory) / 'cache.ndjson'
            cache.write_text('{}\n' + json.dumps(frame) + '\n')
            report = contact_audit(cache, include_inventory=True)
        self.assertEqual(report['contacts'], [])
        self.assertEqual({row['linkKind'] for row in report['wildLinkedEntities']},
                         {'segment', 'carried-body'})

    def test_known_dec04_flower_prefix_stops_before_unknown_suffix(self):
        data = (struct.pack('<IBIBfBBBB', 700, DEC04.header_xor ^ 65, 0x20147a,
                            3, 25, 200, 0, 0, 3) + vu(260) + b'unknown suffix')
        frame = dict(logical=data, world={'entityOffset': 0, 'entityEndOffset': len(data)})
        row = known_flower_prefix(frame, 700, DEC04)
        self.assertEqual((row['radius'], row['health'], row['fields']['flower_flags']), (25, 200, 260))
        self.assertEqual(row['prefixEndOffset'], len(data) - len(b'unknown suffix'))
        self.assertTrue(row['prefixOnly'])
        self.assertFalse(row['full'])
        self.assertNotIn('endOffset', row)
        self.assertNotIn('x', row)
        self.assertIsNone(known_flower_prefix(frame, 701, DEC04))

    def test_nov30_health_style_and_owner_roles_are_distinct(self):
        full = sanitize(dict(flags=NOV30.full_flag, styleBytes=[0, 12],
            healthBytes=[211, 9, 2], opaqueSuffixHex=struct.pack('<IIH', 0, 700, 3).hex()), NOV30)
        self.assertEqual((full['health'], full['renderFlags'], full['layer']), (211, 0, 12))
        self.assertEqual((full['attachedSource'], full['petalOwner']), (0, 700))
        sparse = sanitize(dict(fields={'28': 200, '30': 1, '31': 8, '32': 16}), NOV30)
        self.assertEqual((sparse['health'], sparse['renderFlags'], sparse['layer']), (200, 8, 16))

    def test_current_extended_effects_bit_alignment_and_rotated_owner_handles(self):
        raw = json.loads((ROOT / 'protocol/builds/52618cae.json').read_text())
        raw['transport']['server_compressed'] = 2
        raw['fullComponentReaders'] = [
            dict(id=4, members=[dict(name='radius_flags', type='B'), dict(name='radius', type='f')]),
            dict(id=7, members=[dict(name='x', type='f'), dict(name='y', type='f'),
                               dict(name='parent', type='I'), dict(name='angle', type='H')]),
            dict(id=14, members=[dict(name='effect_flags', type='H')], withoutExtended=True),
            dict(id=17, members=[dict(name='mob_descriptor', type='descriptor'), dict(name='mob_flags', type='B')]),
            dict(id=27, members=[dict(name='attached_source', type='I'), dict(name='petal_owner', type='I')]),
        ]
        spec = recording_spec(raw)
        mask = sum(1 << (value - 1) for value in (4, 7, 14, 17, 27))
        for present in (False, True):
            optional = b'\x01\x08' + vu(300) if present else b'\x00'
            labels = b'\x01\x02' + vu(300) + b'\x07\x05\x00\x00' if present else b'\x00\x00'
            data = (wire_handle(900) + bytes([203 ^ 1 ^ 2 ^ 16]) + struct.pack('<I', mask)
                    + struct.pack('<Bfff', 3, 60, 100, 200) + wire_handle(32779)
                    + struct.pack('<HH', 456, 3) + optional + struct.pack('<f', 1.25)
                    + labels + struct.pack('<f', .5) + bytes([25, 4, 1])
                    + wire_handle(0) + wire_handle(700) + bytes(4))
            row = sanitize(current_extended_full(data, 0, spec), spec)
            self.assertEqual(row['endOffset'], len(data) - 4)
            self.assertEqual((row['x'], row['y'], row['radius']), (100, 200, 60))
            self.assertEqual((row['attachedSource'], row['petalOwner'], row['mobFlags']), (0, 700, 1))

    def test_strict_contacts_ignore_stale_dead_attached_and_world_manager_links(self):
        def mob(handle, x, owner=700, flags=1):
            return dict(handle=handle, full=True, flags=1, offset=10, endOffset=20,
                        radius=10, parent=32779, x=x, y=0, health=255, renderFlags=0,
                        mob={'type': 7, 'rarity': 2}, mobFlags=flags, petalOwner=owner,
                        attachedSource=0, fields={})

        rows = [mob(1, 0), mob(2, 20), mob(3, 0),
                mob(4, 0), mob(5, 100, owner=32806, flags=0), mob(6, 100, owner=32806, flags=0)]
        rows[2]['health'] = 0
        rows[3]['attachedSource'] = 99
        frames = [dict(sequence=1, connection='c', relativeMs=0, buildHash=NOV30.build_hash,
                       shard='fixture', epoch=1, tick=100, deleted=[], rows=rows),
                  dict(sequence=2, connection='c', relativeMs=50, buildHash=NOV30.build_hash,
                       shard='fixture', epoch=1, tick=105, deleted=[],
                       rows=[dict(handle=1, full=False, fields={}, x=0, y=0)]),
                  dict(sequence=3, connection='c', relativeMs=100, buildHash=NOV30.build_hash,
                       shard='fixture', epoch=1, tick=110, deleted=[], rows=[mob(1, 0), mob(2, 20)])]
        with tempfile.TemporaryDirectory() as directory:
            cache = Path(directory) / 'cache.ndjson'
            cache.write_text('{}\n' + ''.join(json.dumps(frame) + '\n' for frame in frames))
            contacts = contact_audit(cache)
        self.assertEqual(len(contacts), 1)
        self.assertEqual(contacts[0]['relation'], 'same-owner-summon')
        self.assertEqual(contacts[0]['samples'], 2)
        self.assertEqual(contacts[0]['longestSurfaceRunSnapshots'], 1)


if __name__ == '__main__':
    unittest.main()
