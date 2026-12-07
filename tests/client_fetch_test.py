"""Exercise the public downloader against a local HTTP origin, never florr.io."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import base64
import gzip
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'tools/client/fetch.py'
BUILD = '0123456789abcdef0123456789abcdef01234567'
PNG = base64.b64decode('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+aN+8AAAAASUVORK5CYII=')
BUNDLE = {
    'client.js': ('text/javascript', '// 中文\r\nconst original = WebAssembly;\r\n'.encode()),
    'client.wasm': ('application/wasm', b'\0asm\x01\0\0\0\0\x01\0'),
    'Ubuntu-B.ttf': ('binary/octet-stream', b'\0\x01\0\0' + bytes(8)),
    'favicon-32x32.png': ('image/png', PNG),
    'favicon-16x16.png': ('image/png', PNG),
    'apple-touch-icon.png': ('image/png', PNG),
    'android-chrome-192x192.png': ('image/png', PNG),
    'android-chrome-512x512.png': ('image/png', PNG),
    'manifest.json': ('application/json', b'{"name":"Fixture","icons":[]}'),
}


class Origin:
    def __init__(self):
        self.bundle = dict(BUNDLE)
        self.failures = {}
        self.requests = []
        origin = self

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                origin.requests.append(self.path)
                if not self.path.startswith('/' + BUILD + '/'):
                    self.send_error(404)
                    return
                name = self.path.rsplit('/', 1)[-1]
                if name in origin.failures:
                    self.send_error(origin.failures[name])
                    return
                if name not in origin.bundle:
                    self.send_error(404)
                    return
                kind, data = origin.bundle[name]
                # curl must decompress the HTTP representation without rewriting
                # the original CRLF or binary bytes archived inside it.
                body = gzip.compress(data)
                self.send_response(200)
                self.send_header('Content-Type', kind)
                self.send_header('Content-Encoding', 'gzip')
                self.send_header('Content-Length', str(len(body)))
                self.send_header('ETag', '"fixture"')
                self.send_header('Set-Cookie', 'not-archive-metadata=1')
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *_):
                pass

        self.server = ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.url = f'http://127.0.0.1:{self.server.server_port}'
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()

    def close(self):
        self.server.shutdown()
        self.server.server_close()
        self.thread.join()


@unittest.skipUnless(shutil.which('curl'), 'curl is required for HTTP archive tests')
class ClientFetchTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='world-client-fetch-')
        self.reference = Path(self.temp.name) / 'reference'
        self.snapshot = self.reference / BUILD[:8]
        self.origin = Origin()

    def tearDown(self):
        self.origin.close()
        self.temp.cleanup()

    def run_tool(self, *extra, build=BUILD, reference=None, success=True):
        result = subprocess.run([
            sys.executable, str(SCRIPT), build, '--reference-dir', str(reference or self.reference),
            '--base-url', self.origin.url, '--timeout', '2', *extra,
        ], capture_output=True, text=True, timeout=25)
        if success:
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout)
            self.assertNotIn('Traceback', result.stderr)
        return result

    def snapshot_bytes(self):
        return {p.name: (p.read_bytes(), p.stat().st_mtime_ns) for p in self.snapshot.iterdir()}

    def test_complete_archive_preserves_response_bytes_and_verifies_offline(self):
        selected = (ROOT / 'data/client.json').read_bytes()
        root_manifest = (ROOT / 'reference/client-manifest.json').read_bytes()
        self.run_tool(build=BUILD.upper())
        self.assertEqual((ROOT / 'data/client.json').read_bytes(), selected)
        self.assertEqual((ROOT / 'reference/client-manifest.json').read_bytes(), root_manifest)
        self.assertEqual(set(p.name for p in self.snapshot.iterdir()), set(BUNDLE) | {
            'download.json', 'client-manifest.json', 'README.md'})
        record = json.loads((self.snapshot / 'download.json').read_text())
        manifest = json.loads((self.snapshot / 'client-manifest.json').read_text())
        self.assertEqual(record['buildHash'], BUILD)
        self.assertEqual(len(record['files']), 9)
        self.assertEqual(manifest['buildHash'], BUILD)
        self.assertEqual(len(manifest['files']), 9)
        for row in record['files']:
            original = BUNDLE[row['path']][1]
            self.assertEqual((self.snapshot / row['path']).read_bytes(), original)
            self.assertEqual(row['bytes'], len(original))
            self.assertEqual(row['sha256'], hashlib.sha256(original).hexdigest())
            self.assertEqual(row['url'], f'{self.origin.url}/{BUILD}/{row["path"]}')
            self.assertEqual(row['status'], 200)
            self.assertEqual(row['headers']['content-encoding'], 'gzip')
            self.assertNotIn('set-cookie', row['headers'])
        requests = len(self.origin.requests)
        self.run_tool('--verify')
        self.assertEqual(len(self.origin.requests), requests, '--verify must not make HTTP requests')

    def test_full_hex_is_required_before_network_or_directory_creation(self):
        for value in ['01234567', BUILD[:-1], BUILD + '0', '../' + BUILD, 'x' * 40]:
            with self.subTest(build=value):
                self.run_tool(build=value, success=False)
        self.assertEqual(self.origin.requests, [])
        self.assertFalse(self.reference.exists())

    def test_missing_remote_asset_leaves_no_partial_snapshot(self):
        self.origin.failures['client.wasm'] = 404
        result = self.run_tool(success=False)
        self.assertIn('client.wasm', result.stderr)
        self.assertFalse(self.snapshot.exists())
        self.assertEqual(list(self.reference.iterdir()), [])

    def test_successful_http_status_cannot_archive_html_or_truncated_binary(self):
        invalid = {
            'client.js': ('text/html', b'<!doctype html><title>Just a moment</title>'),
            'client.wasm': ('application/wasm', b'\0asm\x01\0\0\0\x01\x7fbroken'),
            'Ubuntu-B.ttf': ('binary/octet-stream', b'not a font'),
            'favicon-32x32.png': ('image/png', b'not an image'),
            'manifest.json': ('application/json', b'[]'),
        }
        for index, (name, response) in enumerate(invalid.items()):
            with self.subTest(asset=name):
                self.origin.bundle = {**BUNDLE, name: response}
                reference = Path(self.temp.name) / f'invalid-{index}'
                self.run_tool(reference=reference, success=False)
                self.assertEqual(list(reference.iterdir()), [])

    def test_repeat_downloads_verify_without_rewriting_then_reject_remote_drift(self):
        self.run_tool()
        archived = self.snapshot_bytes()
        self.run_tool()
        self.assertEqual(self.snapshot_bytes(), archived)
        self.origin.bundle['client.js'] = ('text/javascript', b'const changed = WebAssembly;\n')
        result = self.run_tool(success=False)
        self.assertIn('original changed', result.stderr)
        self.assertEqual(self.snapshot_bytes(), archived)

    def test_local_corruption_is_detected_before_network_and_never_replaced(self):
        self.run_tool()
        (self.snapshot / 'client.js').write_bytes(b'corrupted')
        requests = len(self.origin.requests)
        self.run_tool('--verify', success=False)
        self.run_tool(success=False)
        self.assertEqual(len(self.origin.requests), requests)
        self.assertEqual((self.snapshot / 'client.js').read_bytes(), b'corrupted')

    def test_prefix_collision_and_unowned_directory_are_rejected_before_network(self):
        self.run_tool()
        requests = len(self.origin.requests)
        collision = BUILD[:8] + 'f' * 32
        result = self.run_tool(build=collision, success=False)
        self.assertIn('collision', result.stderr)
        shutil.rmtree(self.snapshot)
        self.snapshot.mkdir()
        (self.snapshot / 'keep.txt').write_text('existing unrelated data')
        self.run_tool(success=False)
        self.assertEqual(len(self.origin.requests), requests)
        self.assertEqual((self.snapshot / 'keep.txt').read_text(), 'existing unrelated data')

    def test_historical_manifest_is_supported_without_changing_history(self):
        self.run_tool()
        (self.snapshot / 'download.json').unlink()
        manifest_path = self.snapshot / 'client-manifest.json'
        manifest = json.loads(manifest_path.read_text())
        for row in manifest['files']:
            row['path'] = f'reference/{BUILD[:8]}/{Path(row["path"]).name}'
        manifest['files'].append(dict(path=f'reference/{BUILD[:8]}/analysis/other.json'))
        manifest_path.write_text(json.dumps(manifest))
        archived = self.snapshot_bytes()
        self.run_tool('--verify')
        self.run_tool()
        self.assertEqual(self.snapshot_bytes(), archived)

    def test_symlinks_and_malformed_download_inventory_are_rejected(self):
        self.run_tool()
        wasm = self.snapshot / 'client.wasm'
        other = Path(self.temp.name) / 'outside.wasm'
        wasm.rename(other)
        wasm.symlink_to(other)
        self.run_tool('--verify', success=False)
        wasm.unlink()
        other.rename(wasm)
        record = self.snapshot / 'download.json'
        record.write_text(json.dumps(dict(buildHash=BUILD, files=[None])))
        self.run_tool('--verify', success=False)


if __name__ == '__main__':
    unittest.main()
