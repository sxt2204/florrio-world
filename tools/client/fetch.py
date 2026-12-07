"""Archive public build-addressed florr.io assets without selecting the build.

Requires Python 3.10+ and curl. Downloads are staged and checked before publishing
reference/<first-eight-hex>/. Existing snapshots are verified, never rewritten.
"""
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import datetime, timezone
from pathlib import Path
from urllib.parse import urlsplit
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ASSETS = {
    'client.js': 'text/javascript; charset=utf-8',
    'client.wasm': 'application/wasm',
    'Ubuntu-B.ttf': 'font/ttf',
    'favicon-32x32.png': 'image/png',
    'favicon-16x16.png': 'image/png',
    'apple-touch-icon.png': 'image/png',
    'android-chrome-192x192.png': 'image/png',
    'android-chrome-512x512.png': 'image/png',
    'manifest.json': 'application/manifest+json',
}
HEADERS = {
    'content-type', 'content-length', 'content-encoding', 'date', 'etag',
    'last-modified', 'cache-control', 'age', 'cf-cache-status', 'server',
}


class FetchError(Exception):
    pass


def utc_now():
    return datetime.now(timezone.utc).isoformat(timespec='milliseconds')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def build_hex(value):
    if not re.fullmatch(r'[0-9a-fA-F]{40}', value):
        raise argparse.ArgumentTypeError('build must be the complete 40-character hex hash')
    return value.lower()


def base_url(value):
    parsed = urlsplit(value)
    if (parsed.scheme not in ('http', 'https') or not parsed.hostname or
            parsed.username is not None or parsed.password is not None or
            parsed.query or parsed.fragment):
        raise argparse.ArgumentTypeError('base URL must be an HTTP(S) directory without credentials, query or fragment')
    return value.rstrip('/')


def positive_timeout(value):
    try:
        seconds = int(value)
    except ValueError:
        seconds = 0
    if not 1 <= seconds <= 300:
        raise argparse.ArgumentTypeError('timeout must be 1..300 seconds per HTTP attempt')
    return seconds


def regular_file(path):
    if path.is_symlink() or not path.is_file():
        raise FetchError(f'Expected a regular file: {path}')
    return path.read_bytes()


def validate_asset(name, data, content_type=''):
    if not data or 'text/html' in content_type.lower() or data.lstrip().startswith(b'<'):
        raise FetchError(f'{name}: empty response or HTML instead of an original asset')
    if name == 'client.wasm':
        if len(data) <= 8 or data[:8] != b'\0asm\x01\0\0\0':
            raise FetchError(f'{name}: expected a WebAssembly v1 binary')
        cursor = 8
        while cursor < len(data):
            cursor += 1  # Section id. Full instruction validation is a separate WABT step.
            size = 0
            for shift in range(0, 35, 7):
                if cursor >= len(data):
                    raise FetchError(f'{name}: truncated section length')
                byte = data[cursor]
                cursor += 1
                size |= (byte & 127) << shift
                if byte < 128:
                    break
            else:
                raise FetchError(f'{name}: invalid section length')
            cursor += size
            if cursor > len(data):
                raise FetchError(f'{name}: truncated section body')
    elif name == 'client.js':
        if 'WebAssembly' not in data.decode('utf-8-sig'):
            raise FetchError(f'{name}: missing the expected WebAssembly loader')
    elif name.endswith('.png'):
        if len(data) < 33 or data[:8] != b'\x89PNG\r\n\x1a\n' or data[12:16] != b'IHDR':
            raise FetchError(f'{name}: expected a PNG image')
    elif name.endswith('.ttf'):
        if len(data) < 12 or data[:4] not in (b'\0\x01\0\0', b'OTTO', b'true'):
            raise FetchError(f'{name}: expected an OpenType/TrueType font')
    elif name == 'manifest.json':
        document = json.loads(data)
        if not isinstance(document, dict) or not isinstance(document.get('icons'), list):
            raise FetchError(f'{name}: expected a web app manifest with an icons array')


def load_inventory(snapshot, build):
    if snapshot.is_symlink() or not snapshot.is_dir():
        raise FetchError(f'Expected a snapshot directory, not a symlink: {snapshot}')
    inventories = []
    for name in ('download.json', 'client-manifest.json'):
        source = snapshot / name
        if source.exists() or source.is_symlink():
            document = json.loads(regular_file(source))
            if not isinstance(document, dict) or document.get('buildHash') != build:
                raise FetchError(f'Build prefix collision or wrong snapshot identity in {source}')
            inventories.append((source, document))
    if not inventories:
        raise FetchError(f'{snapshot}: no download.json or client-manifest.json to prove the complete build hash')
    source, document = inventories[0]
    if not isinstance(document.get('files'), list):
        raise FetchError(f'{source}: expected a files array')
    rows = {}
    for row in document['files']:
        # Never use a manifest path as a filesystem destination. Legacy manifests
        # use repository-relative paths; download.json uses direct asset names.
        if not isinstance(row, dict) or not isinstance(row.get('path'), str):
            raise FetchError(f'{source}: invalid file record')
        filename = row['path']
        name = filename if filename in ASSETS else filename.removeprefix(f'reference/{build[:8]}/')
        if name not in ASSETS:
            continue
        if (name in rows or not isinstance(row.get('sha256'), str) or
                not re.fullmatch(r'[0-9a-f]{64}', row['sha256'])):
            raise FetchError(f'{source}: duplicate or invalid identity for {name}')
        if type(row.get('bytes')) is not int or row['bytes'] <= 0:
            raise FetchError(f'{source}: invalid byte length for {name}')
        rows[name] = row
    if set(rows) != set(ASSETS):
        raise FetchError(f'{source}: missing standard assets: {sorted(set(ASSETS) - set(rows))}')
    return rows


def verify_snapshot(snapshot, build):
    rows = load_inventory(snapshot, build)
    for name, row in rows.items():
        data = regular_file(snapshot / name)
        if len(data) != row['bytes'] or digest(data) != row['sha256']:
            raise FetchError(f'Archived bytes differ from their recorded identity: {snapshot / name}')
        validate_asset(name, data)
    return rows


def response_headers(path):
    headers = {}
    for line in path.read_text(encoding='iso-8859-1').splitlines():
        if line.startswith('HTTP/'):
            headers = {}
        elif ':' in line:
            key, value = line.split(':', 1)
            if key.lower() in HEADERS:
                headers[key.lower()] = value.strip()
    return headers


def fetch_one(name, build, base, staging, timeout):
    url = f'{base}/{build}/{name}'
    header_path = staging / (name + '.headers')
    output = staging / name
    result = subprocess.run([
        'curl', '--silent', '--show-error', '--fail', '--location', '--max-redirs', '3',
        '--compressed', '--retry', '2', '--retry-delay', '1',
        '--connect-timeout', str(min(10, timeout)), '--max-time', str(timeout),
        '--proto', '=http,https', '--proto-redir', '=http,https',
        '--dump-header', str(header_path), '--output', str(output),
        '--write-out', '%{http_code}\n%{url_effective}', url,
    ], capture_output=True, text=True, timeout=timeout * 3 + 15)
    if result.returncode:
        raise FetchError(f'{name}: curl failed ({result.returncode}): {result.stderr.strip()}')
    lines = result.stdout.splitlines()
    if len(lines) != 2 or lines[0] != '200':
        raise FetchError(f'{name}: expected HTTP 200, received {result.stdout!r}')
    if lines[1] != url:
        raise FetchError(f'{name}: unexpected redirect away from the requested build URL: {lines[1]}')
    headers = response_headers(header_path)
    data = output.read_bytes()
    validate_asset(name, data, headers.get('content-type', ''))
    header_path.unlink()
    print(f'Fetched {name}: {len(data)} bytes, sha256 {digest(data)}', flush=True)
    return dict(path=name, url=url, observedAtUtc=utc_now(), status=200,
                headers=headers, bytes=len(data), sha256=digest(data))


def repository_path(path):
    try:
        return path.relative_to(ROOT).as_posix()
    except ValueError:
        return str(path)


def write_metadata(staging, snapshot, build, base, started, rows):
    observed = utc_now()
    record = dict(schema='world.client-download/1', buildHash=build,
        snapshotDirectory=repository_path(snapshot), baseUrl=base,
        startedAtUtc=started, observedAtUtc=observed, releaseDate='unknown',
        method='HTTPS/HTTP GET via curl --compressed; decoded entity bytes preserved without text rewriting',
        files=rows)
    manifest = dict(schemaVersion=1, snapshotDate=observed[:10], timezone='UTC',
        observedAtUtc=observed, buildHash=build, releaseDate='unknown',
        snapshotDirectory=repository_path(snapshot), buildEvidence=['download.json'],
        entryCapture=None,
        dependencyCoverage=dict(confirmed='Nine standard public build-addressed assets',
            unconfirmed=['Original homepage', 'Additional/deferred dependencies',
                         'Embedded Wasm resources and runtime utility exports']),
        files=[dict(path=repository_path(snapshot / row['path']), bytes=row['bytes'],
            sha256=row['sha256'], contentType=ASSETS[row['path']], role='required-original',
            url=row['url'], observedAtUtc=row['observedAtUtc'], serveAt='/' + row['path'])
            for row in rows])
    for name, document in [('download.json', record), ('client-manifest.json', manifest)]:
        (staging / name).write_text(json.dumps(document, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    (staging / 'README.md').write_text(
        f'# florr.io build {build[:8]}\n\n'
        f'完整 build：`{build}`。静态资源抓取时间（UTC）：`{observed}`；官方发布日期未知。\n\n'
        '原件、来源URL、HTTP响应、大小及SHA-256见 `download.json`。'
        'JS以二进制保存，保留原换行；未运行客户端。\n\n'
        '此目录只完成标准9项静态资源归档，尚未提取embedded/exports或核对新增依赖。'
        '`client-manifest.json`为初始清单；升级完成前不会自动切换应用。\n\n'
        '后续步骤见仓库 `reference/CLIENT-UPDATE.md`。\n', encoding='utf-8')


def archive(build, reference_dir, base, timeout, jobs):
    snapshot = reference_dir / build[:8]
    existing = verify_snapshot(snapshot, build) if snapshot.exists() or snapshot.is_symlink() else None
    if not shutil.which('curl'):
        raise FetchError('curl is required for downloads; --verify works offline without curl')
    reference_dir.mkdir(parents=True, exist_ok=True)
    started = utc_now()
    with tempfile.TemporaryDirectory(prefix=f'.{build[:8]}-download-', dir=reference_dir) as temp:
        staging = Path(temp) / build[:8]
        staging.mkdir()
        with ThreadPoolExecutor(max_workers=jobs) as pool:
            pending = {pool.submit(fetch_one, name, build, base, staging, timeout): name for name in ASSETS}
            rows = {}
            try:
                for task in as_completed(pending):
                    row = task.result()
                    rows[row['path']] = row
            except Exception:
                for task in pending:
                    task.cancel()
                raise
        rows = [rows[name] for name in ASSETS]
        if snapshot.exists() or snapshot.is_symlink():
            existing = verify_snapshot(snapshot, build)
            for row in rows:
                if (existing[row['path']]['sha256'], existing[row['path']]['bytes']) != (row['sha256'], row['bytes']):
                    raise FetchError(f'Build-addressed original changed: {row["url"]}; existing snapshot preserved')
            print(f'Verified {len(rows)} remote originals against {snapshot}; no files changed')
        else:
            if existing is not None:
                raise FetchError(f'Existing snapshot disappeared during download: {snapshot}')
            write_metadata(staging, snapshot, build, base, started, rows)
            staging.rename(snapshot)
            print(f'Archived {len(rows)} originals in {snapshot}; application selection unchanged')
    return snapshot


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=build_hex, help='complete 40-character build hex')
    parser.add_argument('--reference-dir', type=Path, default=ROOT / 'reference',
                        help='parent directory for <build-prefix>/ (default: repository reference/)')
    parser.add_argument('--base-url', type=base_url, default='https://static.florr.io',
                        help='static asset origin/directory (default: https://static.florr.io)')
    parser.add_argument('--timeout', type=positive_timeout, default=60, help='seconds per HTTP attempt (default: 60)')
    parser.add_argument('--jobs', type=int, choices=range(1, 9), default=4, help='parallel downloads, 1..8 (default: 4)')
    parser.add_argument('--verify', action='store_true', help='verify the nine archived originals offline; do not fetch')
    args = parser.parse_args()
    reference_dir = args.reference_dir.absolute()
    try:
        if args.verify:
            rows = verify_snapshot(reference_dir / args.build[:8], args.build)
            print(f'Verified {len(rows)} archived originals; build {args.build}')
        else:
            archive(args.build, reference_dir, args.base_url, args.timeout, args.jobs)
    except (FetchError, OSError, ValueError, subprocess.TimeoutExpired) as error:
        print(f'Client archive failed: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
