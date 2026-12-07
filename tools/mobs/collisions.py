"""Archive and measure the public florr.io mob collision diagrams (IDs 1..84).

Python 3.10+ and curl; no third-party Python dependencies. SVG bytes are kept
verbatim. Measurements describe the diagrams, not recovered server physics.
"""
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import datetime, timezone
from pathlib import Path
import argparse
import hashlib
import html
import json
import math
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
SOURCE = 'https://florr.io/mobs/collisions/{id}.svg'
IDS = list(range(1, 85))
RED = '#ff2020'
BLUE = '#2060ff'
SVG = '{http://www.w3.org/2000/svg}'
TOKEN = re.compile(r'[A-Za-z]|[-+]?(?:\d*\.\d+|\d+\.?\d*)(?:[eE][-+]?\d+)?')
TOLERANCE = 0.02  # Source coordinates are rounded to .001 SVG units.


def sha(data):
  return hashlib.sha256(data).hexdigest()


def save_json(path, value):
  path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')


def read_json(path):
  return json.loads(path.read_text(encoding='utf-8'))


def svg_root(data):
  root = ET.fromstring(data)
  if root.tag != SVG + 'svg' or root.get('viewBox') != '0 0 300 300':
    raise ValueError('Expected an SVG with viewBox="0 0 300 300"')
  if any(e.tag == SVG + 'script' for e in root.iter()):
    raise ValueError('Unexpected script inside a collision diagram')
  return root


def response_headers(text):
  # curl can include proxy CONNECT and redirect headers. Keep the last response.
  headers = {}
  for line in text.splitlines():
    if line.startswith('HTTP/'):
      headers = {}
    elif ':' in line:
      key, value = line.split(':', 1)
      if key.lower() in ('content-type', 'content-length', 'date', 'etag',
                         'last-modified', 'cache-control', 'age', 'cf-cache-status'):
        headers[key.lower()] = value.strip()
  return headers


def fetch_one(staging, mob_id, timeout):
  path = staging / f'{mob_id}.svg'
  headers_path = staging / f'{mob_id}.headers'
  url = SOURCE.format(id=mob_id)
  fetched = datetime.now(timezone.utc).isoformat(timespec='seconds')
  result = subprocess.run([
    'curl', '--fail', '--location', '--retry', '2', '--connect-timeout', '15',
    '--max-time', str(timeout), '--silent', '--show-error', '--dump-header', str(headers_path),
    '--output', str(path), '--write-out', '%{http_code}\n%{content_type}\n%{url_effective}', url,
  ], capture_output=True, text=True, timeout=timeout * 4 + 30)
  if result.returncode:
    raise ValueError(f'{url}: {result.stderr.strip()}')
  status, content_type, effective_url = result.stdout.splitlines()
  if status != '200' or content_type.split(';')[0] != 'image/svg+xml':
    raise ValueError(f'{url}: HTTP {status}, {content_type}')
  data = path.read_bytes()
  svg_root(data)
  headers = response_headers(headers_path.read_text())
  headers_path.unlink()
  return dict(id=mob_id, path=path.name, url=url, effectiveUrl=effective_url,
              fetchedAt=fetched, httpStatus=200, contentType=content_type,
              bytes=len(data), sha256=sha(data), responseHeaders=headers)


def fetch(output, jobs, timeout):
  if output.exists():
    raise ValueError(f'Archive already exists; use verify or choose a new --output: {output}')
  output.parent.mkdir(parents=True, exist_ok=True)
  with tempfile.TemporaryDirectory(prefix='.mob-collisions-', dir=output.parent) as directory:
    staging = Path(directory)
    with ThreadPoolExecutor(max_workers=jobs) as pool:
      futures = [pool.submit(fetch_one, staging, mob_id, timeout) for mob_id in IDS]
      rows = [future.result() for future in as_completed(futures)]
    rows.sort(key=lambda row: row['id'])
    manifest = dict(schema='florr.mob-collision-archive/1', sourceTemplate=SOURCE,
                    observedAt=rows[0]['fetchedAt'], buildBinding=None,
                    note='Mutable public URLs; HTTP Last-Modified is not a client build identity.',
                    count=len(rows), totalBytes=sum(row['bytes'] for row in rows), files=rows)
    save_json(staging / 'manifest.json', manifest)
    analyze(staging)
    # Publish only after all downloads and geometry checks succeed.
    staging.rename(output)


def add(a, b):
  return (a[0] + b[0], a[1] + b[1])


def scale(a, factor):
  return (a[0] * factor, a[1] * factor)


def midpoint(a, b):
  return scale(add(a, b), 0.5)


def path_segments(d):
  """Decode the M/L/H/V/Q/T/Z subset actually used by the red/blue paths.

  Refuse unsupported syntax rather than silently approximating a changed asset.
  Segments are (start, quadratic-control-or-None, end); moves are omitted.
  """
  tokens = []
  end = 0
  for match in TOKEN.finditer(d):
    if d[end:match.start()].strip(' ,\r\n\t'):
      raise ValueError('Invalid SVG path token')
    tokens.append(match[0])
    end = match.end()
  if d[end:].strip(' ,\r\n\t'):
    raise ValueError('Invalid SVG path suffix')
  segments = []
  current = start = (0.0, 0.0)
  control = command = None
  i = 0

  def numbers(count):
    nonlocal i
    if i + count > len(tokens) or any(t.isalpha() for t in tokens[i:i + count]):
      raise ValueError('Truncated SVG path command')
    values = [float(t) for t in tokens[i:i + count]]
    i += count
    if not all(math.isfinite(value) for value in values):
      raise ValueError('Non-finite SVG coordinate')
    return values

  while i < len(tokens):
    if tokens[i].isalpha():
      command = tokens[i]
      i += 1
    if command is None or command.upper() not in ('M', 'L', 'H', 'V', 'Q', 'T', 'Z'):
      raise ValueError(f'Unsupported SVG path command: {command}')
    upper = command.upper()
    relative = command.islower()
    origin = current if relative else (0.0, 0.0)
    previous = current
    if upper == 'Z':
      current = start
      segments.append((previous, None, current))
      command = control = None
      continue
    if upper in ('M', 'L', 'T'):
      current = add(tuple(numbers(2)), origin)
    elif upper == 'H':
      current = (numbers(1)[0] + origin[0], current[1])
    elif upper == 'V':
      current = (current[0], numbers(1)[0] + origin[1])
    elif upper == 'Q':
      values = numbers(4)
      next_control = add(tuple(values[:2]), origin)
      current = add(tuple(values[2:]), origin)
    if upper == 'M':
      start = current
      command = 'l' if relative else 'L'
      control = None
      continue
    if upper == 'T':
      next_control = add(scale(previous, 2), scale(control, -1)) if control else previous
    if upper in ('Q', 'T'):
      segments.append((previous, next_control, current))
      control = next_control
    else:
      segments.append((previous, None, current))
      control = None
  if not segments:
    raise ValueError('Empty SVG path')
  return segments


def point(segment, t):
  a, control, b = segment
  if control is None:
    return add(scale(a, 1 - t), scale(b, t))
  return add(add(scale(a, (1 - t) ** 2), scale(control, 2 * t * (1 - t))), scale(b, t * t))


def bounds(segments):
  points = []
  for segment in segments:
    a, control, b = segment
    points.extend((a, b))
    if control is not None:
      for axis in (0, 1):
        denominator = a[axis] - 2 * control[axis] + b[axis]
        if denominator:
          t = (a[axis] - control[axis]) / denominator
          if 0 < t < 1:
            points.append(point(segment, t))
  return [min(p[0] for p in points), min(p[1] for p in points),
          max(p[0] for p in points), max(p[1] for p in points)]


def segment_distance(p, a, b):
  delta = add(b, scale(a, -1))
  length = delta[0] ** 2 + delta[1] ** 2
  fraction = sum((p[i] - a[i]) * delta[i] for i in (0, 1)) / length if length else 0
  nearest = add(a, scale(delta, max(0.0, min(1.0, fraction))))
  return math.dist(p, nearest)


def primitive(segments):
  straight = [(a, b) for a, control, b in segments
              if control is None and math.dist(a, b) > TOLERANCE]
  box = bounds(segments)
  if not straight:
    a = b = ((box[0] + box[2]) / 2, (box[1] + box[3]) / 2)
    radius = (box[2] - box[0] + box[3] - box[1]) / 4
    kind = 'circle'
  elif len(straight) == 2:
    # Oppositely directed tangent edges connect the same two round caps.
    (p, q), (s, t) = straight
    a, b = midpoint(q, s), midpoint(p, t)
    radius = (math.dist(q, s) + math.dist(p, t)) / 4
    if abs(math.dist(q, s) - math.dist(p, t)) > TOLERANCE:
      raise ValueError('Capsule caps have different diameters')
    kind = 'capsule'
  else:
    raise ValueError(f'Expected a circle or capsule; found {len(straight)} straight edges')
  a, b = sorted((a, b))
  # Independently check every decoded curve, including implicit Q/T commands.
  error = max(abs(segment_distance(point(segment, j / 16), a, b) - radius)
              for segment in segments for j in range(17))
  if not radius > 0 or error > TOLERANCE:
    raise ValueError(f'Path is not a {kind}: sampled boundary residual={error:.6f}')
  return dict(kind=kind, a=list(a), b=list(b), radius=radius, bounds=box,
              maxSampledBoundaryErrorSvg=error)


def rounded(value):
  if isinstance(value, float):
    return round(value, 8) or 0.0
  if isinstance(value, list):
    return [rounded(item) for item in value]
  if isinstance(value, dict):
    return {key: rounded(item) for key, item in value.items()}
  return value


def measure(data):
  root = svg_root(data)
  parents = {child: parent for parent in root.iter() for child in parent}
  red, blue = [], []
  for index, element in enumerate(root.iter()):
    if element.get('stroke') != RED and element.get('fill') != BLUE:
      continue
    cursor = element
    while cursor is not None:
      if cursor.get('transform') or cursor.get('clip-path'):
        raise ValueError('Transformed or clipped overlay needs an explicit geometry update')
      cursor = parents.get(cursor)
    segments = path_segments(element.attrib['d'])
    if element.get('stroke') == RED:
      shape = primitive(segments)
      shape['sourceElementIndex'] = index
      red.append(shape)
    else:
      radii = [math.dist(point(segment, j / 16), (150, 150))
               for segment in segments for j in range(17)]
      blue.append(dict(center=[150, 150], innerRadius=min(radii), outerRadius=max(radii),
                       centerlineRadiusEstimate=(min(radii) + max(radii)) / 2))
  if not red or len(blue) > 1:
    raise ValueError('Expected red outlines and at most one blue reference ring')
  category = 'compound' if len(red) > 1 else red[0]['kind']
  if not blue and category != 'circle':
    raise ValueError('Non-circular diagram has no blue reference ring')
  unit = blue[0]['centerlineRadiusEstimate'] if blue else red[0]['radius']
  local = []
  for shape in red:
    local.append(dict(kind=shape['kind'],
                      a=[(x - 150) / unit for x in shape['a']],
                      b=[(x - 150) / unit for x in shape['b']], radius=shape['radius'] / unit))
  envelope = max(max(math.hypot(*shape['a']), math.hypot(*shape['b'])) + shape['radius']
                 for shape in local)
  return rounded(dict(category=category, primitiveCount=len(red), svgOrigin=[150, 150],
                      svgPrimitives=red, blueReferenceRing=blue[0] if blue else None,
                      normalization=dict(svgUnitsPerReferenceRadius=unit,
                                         status='diagram-relative; wire-radius binding unverified'),
                      localPrimitives=local, conservativeRadiusRatio=envelope))


def geometry(archive):
  manifest = read_json(archive / 'manifest.json')
  if [row['id'] for row in manifest['files']] != IDS or manifest.get('count') != 84:
    raise ValueError('Manifest must contain each ID 1..84 once, in ascending order')
  context_path = archive / 'catalog-context.json'
  context_bytes = context_path.read_bytes()
  catalog = json.loads(context_bytes)
  definitions = {row['id']: row for row in catalog['mobs']}
  rows = []
  total = 0
  for source in manifest['files']:
    mob_id = source['id']
    if source['path'] != f'{mob_id}.svg':
      raise ValueError(f'Unexpected path for ID {mob_id}')
    data = (archive / source['path']).read_bytes()
    if len(data) != source['bytes'] or sha(data) != source['sha256']:
      raise ValueError(f'Archive digest/size mismatch: {source["path"]}')
    total += len(data)
    definition = definitions.get(mob_id)
    if definition is None and mob_id != 57:
      raise ValueError(f'No catalog identity for ID {mob_id}')
    rows.append(dict(id=mob_id, sid=definition['sid'] if definition else 'dummy',
                     name=definition['name'] if definition else 'Target Dummy',
                     role=definition['role'] if definition else 'map-object',
                     catalogEntry=definition is not None,
                     currentSimulation=definition['simulation'] if definition else None,
                     source=dict(path=source['path'], sha256=source['sha256']), **measure(data)))
  if total != manifest.get('totalBytes'):
    raise ValueError('Manifest totalBytes mismatch')
  return dict(schema='florr.mob-collision-geometry/1',
              observedAt=manifest['observedAt'],
              archiveManifestSha256=sha((archive / 'manifest.json').read_bytes()),
              catalog=dict(**catalog['source'], clientBuild=catalog['clientBuild'],
                           contextPath=context_path.name, contextSha256=sha(context_bytes)),
              coordinateSystem=dict(origin=[150, 150], x='SVG right', y='SVG down',
                                    worldTransform='position + R * rotate(local, facingAngle)',
                                    referenceRadiusBinding='unverified; blue ring is a candidate'),
              extraction=dict(pathCommands='M L H V Q T Z', boundarySamplesPerSegment=17,
                              maximumAcceptedSampledErrorSvg=TOLERANCE,
                              note='Circle/capsule fits to rounded path data, not exact original constants.'),
              summary=dict(diagrams=84, catalogMobs=sum(row['catalogEntry'] for row in rows),
                           centeredCircleMobs=sum(row['category'] == 'circle' for row in rows),
                           singleCapsuleMobs=sum(row['category'] == 'capsule' for row in rows),
                           compoundMobs=sum(row['category'] == 'compound' for row in rows),
                           primitives=sum(row['primitiveCount'] for row in rows),
                           circles=sum(p['kind'] == 'circle' for row in rows for p in row['svgPrimitives']),
                           capsules=sum(p['kind'] == 'capsule' for row in rows for p in row['svgPrimitives'])),
              mobs=rows)


def gallery(document):
  cards = []
  summary = document['summary']
  introduction = (f'{html.escape(document["observedAt"])} 原站归档。'
                  f'{summary["centeredCircleMobs"]} 个单圆、'
                  f'{summary["singleCapsuleMobs"]} 个单胶囊、'
                  f'{summary["compoundMobs"]} 个组合，共 {summary["primitives"]} 个图元。')
  for row in document['mobs']:
    label = f'{row["id"]} {row["name"]} ({row["sid"]})'
    parameters = json.dumps(row['localPrimitives'], ensure_ascii=False, indent=2)
    cards.append(f'<article data-search="{html.escape(label.lower())}" '
                 f'data-category="{row["category"]}"><h2>{html.escape(label)}</h2>'
                 f'<a href="{row["id"]}.svg"><img loading="lazy" src="{row["id"]}.svg" '
                 f'alt="{html.escape(label)} collision diagram"></a>'
                 f'<p>{row["category"]} · {row["primitiveCount"]} shapes · '
                 f'bound ≈ {row["conservativeRadiusRatio"]:.4f} R</p>'
                 f'<details><summary>Diagram-relative parameters</summary>'
                 f'<pre>{html.escape(parameters)}</pre></details></article>')
  return '''<!doctype html>
<html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Mob collision reference — 1..84</title>
<style>
body{font:15px system-ui,sans-serif;margin:24px;background:#f4f4f1;color:#202522}
h1{font-size:24px}p{line-height:1.6}nav{display:flex;gap:12px;flex-wrap:wrap;margin:20px 0}
input,select{font:inherit;padding:10px;border:1px solid #aaa;border-radius:6px}
main{display:grid;grid-template-columns:repeat(auto-fill,minmax(260px,1fr));gap:16px}
article{background:white;border:1px solid #ddd;border-radius:10px;padding:16px}
article[hidden]{display:none}h2{font-size:15px;margin:0}img{width:100%;aspect-ratio:1}
pre{white-space:pre-wrap;font-size:12px}summary{cursor:pointer}a{color:#185c47}
</style>
<h1>Mob 新版碰撞图：1..84</h1>
<p>''' + introduction + '''
红色为下载图中的碰撞轮廓；蓝色虚线仅作候选半径基准，其与 wire radius 的绑定尚未验证。
参数来自圆整到 .001 的 SVG，不是原服精确常量。此页面独立于游戏客户端。</p>
<p><a href="manifest.json">下载清单 / SHA-256</a> · <a href="geometry.json">完整几何参数</a></p>
<nav><input id="search" placeholder="按 ID、名称搜索" aria-label="搜索怪物">
<select id="category" aria-label="碰撞形状"><option value="">所有形状</option>
<option value="circle">单圆</option><option value="capsule">单胶囊</option>
<option value="compound">组合</option></select><span id="count"></span></nav>
<main>''' + '\n'.join(cards) + '''</main>
<script>
const search=document.querySelector('#search'),category=document.querySelector('#category');
function filter(){let count=0;for(const card of document.querySelectorAll('article')){
card.hidden=!card.dataset.search.includes(search.value.toLowerCase())||
(category.value!==''&&category.value!==card.dataset.category);if(!card.hidden)count++;}
document.querySelector('#count').textContent=`${count} / 84`;}
search.addEventListener('input',filter);category.addEventListener('change',filter);filter();
</script></html>
'''


def analyze(archive):
  # Freeze identity/radius context separately so verify remains fully offline
  # and reproducible after the application's selected client is upgraded.
  context_path = archive / 'catalog-context.json'
  if not context_path.exists():
    data = (ROOT / 'data/catalog/catalog.json').read_bytes()
    catalog = json.loads(data)
    save_json(context_path, dict(schema='florr.mob-collision-catalog-context/1',
                               source=dict(path='data/catalog/catalog.json', sha256=sha(data)),
                               clientBuild=catalog['clientBuild'],
                               mobs=[{key: row[key] for key in ('id', 'sid', 'name', 'role', 'simulation')}
                                     for row in catalog['mobs']]))
  document = geometry(archive)
  save_json(archive / 'geometry.json', document)
  (archive / 'index.html').write_text(gallery(document), encoding='utf-8')
  return document


def verify(archive):
  expected = geometry(archive)
  if read_json(archive / 'geometry.json') != expected:
    raise ValueError('geometry.json differs from offline extraction; run analyze')
  if (archive / 'index.html').read_text(encoding='utf-8') != gallery(expected):
    raise ValueError('index.html differs from geometry; run analyze')
  return expected


def main():
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument('action', choices=('fetch', 'analyze', 'verify'))
  parser.add_argument('--output', type=Path,
                      default=ROOT / 'reference/mob-collisions/2026-12-07')
  parser.add_argument('--jobs', type=int, choices=range(1, 9), default=8)
  parser.add_argument('--timeout', type=int, choices=range(1, 301), default=60)
  args = parser.parse_args()
  try:
    output = args.output.absolute()
    if args.action == 'fetch':
      fetch(output, args.jobs, args.timeout)
    document = analyze(output) if args.action == 'analyze' else verify(output)
    print(json.dumps(document['summary'], ensure_ascii=False))
    print(output)
  except (OSError, ValueError, KeyError, ET.ParseError, subprocess.TimeoutExpired) as error:
    print(f'Mob collision archive failed: {error}', file=sys.stderr)
    return 1
  return 0


if __name__ == '__main__':
  sys.exit(main())
