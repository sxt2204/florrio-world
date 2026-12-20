"""Regression boundaries for Hel evidence and client rarity inheritance."""

import json
from pathlib import Path
import unittest

from tools.catalog.hel_report import parameters, resolved_rarities
from tools.catalog.generate import mob_derived


ROOT = Path(__file__).resolve().parents[2]


class HelEvidenceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = json.loads((ROOT / 'data/catalog/catalog.json').read_text())
        cls.behaviors = json.loads((ROOT / 'data/behaviors/behaviors.json').read_text())
        cls.audit = json.loads((ROOT / 'docs/protocol/evidence/hel-mob-audit.json').read_text())

    def test_resolved_rarity_uses_delta_inheritance_and_replaces_tooltip(self):
        row = dict(rarities=[
            dict(rarity=0, status='exported', raw=dict(exp=1, tooltip=[
                ['Mob/Attribute/Health', 50], ['Mob/Attribute/Armor', 1]])),
            dict(rarity=1, status='exported', raw=dict(tooltip=[['Mob/Attribute/Health', 100]])),
            dict(rarity=2, status='empty', raw={}),
        ])
        result = resolved_rarities(row, mob_derived)
        self.assertEqual(result[1]['values']['exp'], 1)
        self.assertNotIn('armor', result[1]['values'])
        self.assertEqual(result[2]['values'], result[1]['values'])
        self.assertEqual(result[2]['rawStatus'], 'empty')
        self.assertEqual(result[2]['sourceRarity'], 1)

    def test_complete_parameter_reference_preserves_client_stats_and_missing_body(self):
        report = parameters(self.catalog, self.behaviors)
        mobs = {row['id']: row for row in report['mobs']}
        self.assertEqual(set(mobs), {18, 55, 58, 59, 60, 61, 63})
        for row in mobs.values():
            self.assertEqual(len(row['rarities']), 10)
            self.assertEqual(row['rarities'][9]['rawStatus'], 'empty')
            self.assertEqual(row['rarities'][9]['values'], row['rarities'][8]['values'])
        self.assertEqual(mobs[55]['rarities'][1]['values']['exp'], 1)
        self.assertEqual(mobs[60]['catalogStatus'], 'name-only')
        self.assertEqual(mobs[60]['statParentId'], 59)
        self.assertEqual(mobs[60]['sourceRawStatus'], 'missing')
        self.assertEqual(mobs[60]['rarities'], mobs[59]['rarities'])
        spider = mobs[58]['rarities'][0]['values']['attributes']
        self.assertEqual(spider['poison_total'], 80)
        self.assertEqual(spider['poison_per_second'], 30)
        self.assertAlmostEqual(spider['poison_duration_seconds'], 8 / 3)
        wasp = mobs[61]['rarities'][0]['values']['attributes']
        self.assertEqual((wasp['missile_health'], wasp['missile_damage']), (2.5, 5))
        mark = next(row for row in report['petals'] if row['id'] == 61)
        self.assertEqual([r['values']['activationMs'] for r in mark['rarities']],
                         [960000, 480000, 240000, 120000, 60000, 30000, 10000, 4000, 2000, 2000])
        self.assertEqual([r['values']['attributes']['lock_in_hel'] for r in mark['rarities']],
                         [300] * 8 + [3600] * 2)

    def test_bounded_recording_has_expected_geometry_native_entities_and_chains(self):
        audit = self.audit
        self.assertEqual(audit['recordedBuild'], self.catalog['clientBuild'])
        self.assertEqual(audit['centipedeObservedChainSizes'], {'3': 1, '10': 6})
        expected = {55: 40, 58: 17, 61: 30, 63: 25}
        for row in audit['geometry']:
            if row['type'] in expected:
                self.assertAlmostEqual(row['normalizedRadius']['percentiles']['50'],
                                       expected[row['type']], places=4)
            self.assertLessEqual(row['rarity'], 6)
        attacks = audit['attacks']
        self.assertEqual(attacks['beetle']['nativeProjectileType'], 10)
        self.assertEqual(attacks['wasp']['nativeProjectileType'], 9)
        self.assertEqual(attacks['spider']['nativeWebFlags'], [0])
        self.assertAlmostEqual(attacks['wasp']['detachedSpeed']['percentiles']['50'], 600, delta=.1)
        self.assertAlmostEqual(audit['beetleTurning']['absoluteRadiansPerSecond']
                               ['percentiles']['99'], 1.4, delta=.005)
        idle = {row['type']: row for row in audit['healthyIdleMotion']['cohorts']}
        for kind in (55, 58):
            self.assertGreater(idle[kind]['samples'], 10000)
            self.assertLess(idle[kind]['percentiles']['50'], 60)
            self.assertLess(idle[kind]['percentiles']['90'], 130)
        mounts = {(r['x'], r['y']): r for r in attacks['wasp']['normalizedMountAngles']}
        bands = {(24, 18): (0, .2), (20, 12): (-.5, -.3), (16, 2): (.1, .3),
                 (18, -9): (-.2, 0), (24, -16): (.2, .4)}
        for xy, (lower, upper) in bands.items():
            self.assertGreater(mounts[xy]['samples'], 1000)
            self.assertGreaterEqual(mounts[xy]['minimum'], lower - .001)
            self.assertLessEqual(mounts[xy]['maximum'], upper + .001)

    def test_complete_gambler_rings_keep_same_rarity_and_progressive_loadout(self):
        gambler = self.audit['gambler']
        self.assertEqual(gambler['rarityMismatches'], 0)
        radii = {46: 10, 67: 14, 75: 13, 76: 13, 102: 13}
        for row in gambler['petalRadii']:
            self.assertEqual(row['minimum'], radii[row['type']])
            self.assertEqual(row['maximum'], radii[row['type']])
        for row in gambler['orbitDistances']:
            self.assertAlmostEqual(row['sourceSurfaceDistance']['percentiles']['50'], 110, delta=10)
        order = [46, 67, 75, 76, 102, 75, 76, 67, 102, 75]
        for row in gambler['completeRings']:
            expected = {str(kind): order[:min(10, 5 + row['rarity'])].count(kind)
                        for kind in set(order)}
            self.assertTrue(row['variants'])
            for variant in row['variants']:
                self.assertEqual(variant['types'], expected)


if __name__ == '__main__':
    unittest.main()
