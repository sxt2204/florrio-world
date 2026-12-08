"""Independent geometry and offline archive checks; no network required."""

import importlib.util
import math
from pathlib import Path
import shutil
import tempfile
import unittest
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('mob_collisions', ROOT / 'tools/mobs/collisions.py')
collisions = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(collisions)
ARCHIVE = ROOT / 'reference/mob-collisions/2026-12-07'


def arc(center, radius, start, end, steps=32):
  """Quadratic arcs built from intersecting tangents, independently of the fitter."""
  result = []
  def at(angle, distance=radius):
    return (center[0] + distance * math.cos(angle),
            center[1] + distance * math.sin(angle))
  for i in range(steps):
    a = start + (end - start) * i / steps
    b = start + (end - start) * (i + 1) / steps
    control = at((a + b) / 2, radius / math.cos((b - a) / 2))
    result.append((at(a), control, at(b)))
  return result


def capsule(a, b, radius):
  angle = math.atan2(b[1] - a[1], b[0] - a[0])
  first = arc(b, radius, angle + math.pi / 2, angle - math.pi / 2)
  second = arc(a, radius, angle - math.pi / 2, angle - 3 * math.pi / 2)
  return [(second[-1][2], None, first[0][0]), *first,
          (first[-1][2], None, second[0][0]), *second]


class GeometryTest(unittest.TestCase):
  def assert_point(self, actual, expected):
    self.assertAlmostEqual(actual[0], expected[0], places=6)
    self.assertAlmostEqual(actual[1], expected[1], places=6)

  def test_known_circle(self):
    center, radius = (143.0, 163.0), 11.0
    shape = collisions.primitive(arc(center, radius, 0, 2 * math.pi, 64))
    self.assertEqual(shape['kind'], 'circle')
    self.assert_point(shape['a'], center)
    self.assert_point(shape['b'], center)
    self.assertAlmostEqual(shape['radius'], radius, places=6)

  def test_known_horizontal_vertical_and_oblique_capsules(self):
    for angle in (0, math.pi / 2, .73, -1.1):
      with self.subTest(angle=angle):
        a = (123.0, 146.0)
        b = (a[0] + 41 * math.cos(angle), a[1] + 41 * math.sin(angle))
        shape = collisions.primitive(capsule(a, b, 7.5))
        self.assertEqual(shape['kind'], 'capsule')
        expected_a, expected_b = sorted((a, b))
        self.assert_point(shape['a'], expected_a)
        self.assert_point(shape['b'], expected_b)
        self.assertAlmostEqual(shape['radius'], 7.5, places=6)

  def test_implicit_quadratic_and_smooth_commands(self):
    segments = collisions.path_segments('M10 20 Q12 24 14 20 16 16 18 20 T22 20 26 20')
    self.assertEqual(segments, [
      ((10., 20.), (12., 24.), (14., 20.)),
      ((14., 20.), (16., 16.), (18., 20.)),
      ((18., 20.), (20., 24.), (22., 20.)),
      ((22., 20.), (24., 16.), (26., 20.)),
    ])

  def test_relative_lines_and_smooth_reset(self):
    segments = collisions.path_segments('m10 20 2 0 h3 v4 q1 2 3 4 t5 6 l2 0 t3 0 z')
    self.assertEqual(segments[0], ((10., 20.), None, (12., 20.)))
    self.assertEqual(segments[3], ((15., 24.), (16., 26.), (18., 28.)))
    self.assertEqual(segments[4], ((18., 28.), (20., 30.), (23., 34.)))
    self.assertEqual(segments[6], ((25., 34.), (25., 34.), (28., 34.)))
    self.assertEqual(segments[-1], ((28., 34.), None, (10., 20.)))

  def test_unsupported_or_invalid_paths_fail(self):
    for path in ('M0 0 A1 1 0 0 0 1 1', 'M0 0 Q1 2 3', 'M0 0 L1@2',
                 'M0 0 L1e999 0', 'M0 0'):
      with self.subTest(path=path), self.assertRaises(ValueError):
        collisions.path_segments(path)

  def test_non_circular_shapes_fail(self):
    with self.assertRaises(ValueError):
      collisions.primitive(collisions.path_segments('M0 0 L10 0 10 10 0 10 Z'))
    ellipse = [((a[0] * 2, a[1]), (c[0] * 2, c[1]), (b[0] * 2, b[1]))
               for a, c, b in arc((0, 0), 10, 0, 2 * math.pi, 64)]
    with self.assertRaises(ValueError):
      collisions.primitive(ellipse)

  def test_overlay_transform_is_not_silently_ignored(self):
    data = (ARCHIVE / '1.svg').read_bytes()
    self.assertEqual(collisions.measure(data)['category'], 'circle')
    transformed = data.replace(b'<svg ', b'<svg transform="scale(2)" ', 1)
    self.assertNotEqual(data, transformed)
    with self.assertRaises(ValueError):
      collisions.measure(transformed)


class ArchiveTest(unittest.TestCase):
  def copy_archive(self, destination):
    return Path(shutil.copytree(ARCHIVE, destination / 'archive'))

  def test_all_84_and_characteristic_shapes(self):
    document = collisions.verify(ARCHIVE)
    self.assertEqual(document['summary'], dict(
      diagrams=84, catalogMobs=83, centeredCircleMobs=51, singleCapsuleMobs=11,
      compoundMobs=22, primitives=125, circles=84, capsules=41))
    mobs = {row['id']: row for row in document['mobs']}
    self.assertEqual([i for i, row in mobs.items() if row['category'] != 'circle'], [
      4, 6, 7, 8, 10, 11, 22, 23, 27, 28, 29, 30, 38, 39, 43, 44, 46,
      47, 51, 52, 54, 55, 56, 61, 65, 71, 73, 74, 77, 78, 79, 80, 82])
    self.assertEqual(mobs[29]['primitiveCount'], 5)
    self.assertEqual(mobs[61]['primitiveCount'], 4)
    self.assertFalse(mobs[57]['catalogEntry'])
    self.assertEqual(mobs[57]['name'], 'Target Dummy')
    self.assertEqual(mobs[84]['sid'], 'crystal')
    for row in mobs.values():
      for shape in row['svgPrimitives']:
        self.assertLess(shape['maxSampledBoundaryErrorSvg'], .005)
      if row['category'] == 'circle':
        # Source coordinates are rounded to .001 SVG units.
        for coordinate in row['svgPrimitives'][0]['a']:
          self.assertAlmostEqual(coordinate, 150., delta=.001)
        self.assertEqual(row['localPrimitives'][0]['radius'], 1.)
    # These approximate ratios independently distinguish the candidate shapes.
    self.assertAlmostEqual(mobs[6]['localPrimitives'][0]['radius'], .675, delta=.0001)
    self.assertAlmostEqual(mobs[6]['conservativeRadiusRatio'], 1.275, delta=.0001)
    self.assertAlmostEqual(mobs[29]['conservativeRadiusRatio'], 1.675, delta=.0001)

  def test_digest_corruption_fails(self):
    with tempfile.TemporaryDirectory() as directory:
      archive = self.copy_archive(Path(directory))
      with (archive / '1.svg').open('ab') as stream:
        stream.write(b'\n')
      with self.assertRaisesRegex(ValueError, 'digest/size mismatch'):
        collisions.verify(archive)

  def test_missing_or_duplicate_ids_fail(self):
    with tempfile.TemporaryDirectory() as directory:
      archive = self.copy_archive(Path(directory))
      manifest = collisions.read_json(archive / 'manifest.json')
      for rows in (manifest['files'][:-1], [manifest['files'][0]] + manifest['files'][:-1]):
        with self.subTest(count=len(rows)):
          collisions.save_json(archive / 'manifest.json', dict(manifest, files=rows))
          with self.assertRaisesRegex(ValueError, 'each ID 1..84 once'):
            collisions.verify(archive)

  def test_verification_uses_frozen_catalog_without_application_files(self):
    with tempfile.TemporaryDirectory() as directory, patch.object(collisions, 'ROOT', Path(directory)):
      # No data/catalog/catalog.json exists at this ROOT. Verify is still offline.
      self.assertEqual(collisions.verify(ARCHIVE)['summary']['diagrams'], 84)


if __name__ == '__main__':
  unittest.main()
