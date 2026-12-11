import json
from pathlib import Path
import unittest

from tools.recording.audit.summon_sizes import fit_group, size_inventory

ROOT = Path(__file__).resolve().parents[2]


def frame(sequence, rows, connection='c', epoch=1, shard='fixture', deleted=()):
    return dict(sequence=sequence, connection=connection, relativeMs=sequence * 50,
                buildHash='fixture', shard=shard, epoch=epoch, tick=sequence * 5,
                rows=rows, deleted=deleted)


def mob(handle, kind, rarity, radius, owner=32806, flags=0):
    return dict(handle=handle, full=True, offset=10, endOffset=30,
                mob=dict(type=kind, rarity=rarity), mobFlags=flags,
                radius=radius, petalOwner=owner)


class SummonSizesTests(unittest.TestCase):
    def test_sparse_radius_changes_and_full_resets_preserve_provenance(self):
        rows = [frame(1, [mob(10, 7, 3, 24.77124786376953, 700, 1)]),
                frame(2, [dict(handle=10, full=False, offset=40, endOffset=50, radius=25)]),
                frame(3, [dict(handle=10, full=True, offset=60, endOffset=70,
                               mob=dict(type=7, rarity=3), mobFlags=1)]),
                frame(4, [dict(handle=10, full=False, offset=80, endOffset=90, radius=26)])]
        group = size_inventory(rows)['sizes'][0]
        self.assertEqual(group['uniqueShardEpochHandles'], 1)
        self.assertEqual(group['entityRadiusMeasurements'], 3)
        self.assertEqual(group['entitiesWithRadiusChanges'], 1)
        self.assertEqual(group['radiusRange'], [24.77124786376953, 26])
        maximum = next(row for row in group['witnesses'] if row['radius'] == 26)
        self.assertEqual(maximum['radiusObservation']['sequence'], 4)
        self.assertEqual(maximum['descriptorObservation']['sequence'], 3)
        # The full reset without a radius is not allowed to reuse a stale size.
        self.assertEqual(size_inventory(rows[:3])['sizes'][0]['entityRadiusMeasurements'], 2)

    def test_shard_epoch_identity_and_player_wild_link_roles(self):
        rows = [mob(1, 7, 3, 24.77124786376953, 700, 1),
                mob(2, 7, 3, 38, 3), mob(3, 8, 3, 76),
                mob(4, 14, 2, 52.5), mob(5, 15, 2, 52.5, 4),
                mob(6, 80, 2, 45), mob(7, 81, 2, 60, 6),
                mob(8, 42, 2, 21, 6), mob(9, 42, 2, 21)]
        report = size_inventory([frame(1, rows), frame(2, rows, connection='second'),
                                 frame(3, rows, epoch=2), frame(4, rows, shard='another')])
        groups = {(row['category'], row['type']): row for row in report['sizes']}
        self.assertEqual(groups['player', 7]['uniqueShardEpochHandles'], 3)
        self.assertEqual(groups['offspring', 7]['sourceType'], 8)
        self.assertEqual(groups['offspring', 7]['radiusRange'], [38, 38])
        self.assertIn(('segment', 15), groups)
        self.assertIn(('carried-body', 81), groups)
        self.assertEqual(groups['carrier-linked-offspring', 42]['uniqueShardEpochHandles'], 3)
        self.assertNotIn(('offspring', 42), groups)  # World-manager links are not parents.

    def test_all_recorded_player_sizes_and_wild_controls(self):
        report = json.loads((ROOT / 'docs/recording/evidence/summon-sizes.json').read_text())
        catalog = json.loads((ROOT / 'data/catalog/catalog.json').read_text())
        mobs = {row['id']: row for row in catalog['mobs']}
        self.assertEqual((report['recordingCount'], report['worldSnapshots']), (30, 71873))
        self.assertAlmostEqual(report['fit']['fittedExponent'], 1 / 3, delta=1e-7)
        fixed_count, storm_count, square_count = 0, 0, 0
        held_out = set()
        for recording in report['recordings']:
            for group in recording['sizes']:
                fit = fit_group(group, mobs)
                if group['category'] in ('offspring', 'carrier-linked-offspring', 'wild-control'):
                    self.assertTrue(fit['withinPredictedBounds'], (recording['recording'], group['sid']))
                if group['category'] != 'player':
                    continue
                self.assertEqual(group['entitiesWithRadiusChanges'], 0)
                count = group['uniqueShardEpochHandles']
                if group['type'] in (7, 10):
                    fixed_count += count
                    held_out.add((group['type'], group['rarity']))
                    self.assertTrue(fit['exactWireMatch'])
                    self.assertEqual(fit['maxAbsoluteError'], 0)
                elif group['type'] == 25:
                    storm_count += count
                    self.assertTrue(fit['withinPredictedBounds'])
                elif group['type'] == 18:
                    square_count += count
                    self.assertEqual(fit['predictedRadiusRange'], [30, 30])
        self.assertEqual((fixed_count, storm_count, square_count), (75, 216, 4))
        self.assertEqual(held_out, {(7, 2), (7, 3), (7, 5), (7, 6), (10, 3), (10, 5), (10, 6)})


if __name__ == '__main__':
    unittest.main()
