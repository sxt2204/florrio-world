import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { createHash } from 'node:crypto';

const file = (name) => new URL(`../${name}`, import.meta.url);
test('codec golden fixtures retain frozen-client identity and exact original samples', async () => {
  const [json, tsv, manifestBytes] = await Promise.all([
    readFile(file('docs/protocol/fixtures/codec-original.json')),
    readFile(file('docs/protocol/fixtures/codec-original.tsv'), 'utf8'),
    readFile(file('reference/client-manifest.json')),
  ]);
  const report = JSON.parse(json);
  const manifest = JSON.parse(manifestBytes);
  assert.equal(report.status, 'passed');
  assert.equal(report.buildHash, manifest.buildHash);
  assert.equal(report.manifestSha256, createHash('sha256').update(manifestBytes).digest('hex'));
  assert.equal(
    report.wasmSha256,
    manifest.files.find((f) => f.path.endsWith('/client.wasm')).sha256,
  );
  assert.equal(report.samples.length, 500);
  assert.equal(report.samples.filter((s) => s.acceptedByLocalPolicy).length, 476);
  const rows = report.samples.map((s) =>
    [
      s.operation,
      s.chain,
      Number(s.acceptedByLocalPolicy),
      s.inputHex || '-',
      s.outputHex || '-',
      ...s.before,
      ...s.after,
    ].join('\t'),
  );
  assert.deepEqual(
    tsv.split('\n').filter((s) => s && !s.startsWith('#')),
    rows,
  );
});
