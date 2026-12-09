import assert from 'node:assert/strict';
import path from 'node:path';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { createHash } from 'node:crypto';
import { parseArgs } from 'node:util';
import { root, verifyReference } from './verify.mjs';
import { launchBrowser, observedPage, readRuntime, defaultBrowser } from './browser.mjs';
import { startWorldHost } from './serve.mjs';

const { values } = parseArgs({
  options: {
    url: { type: 'string' },
    output: { type: 'string', default: 'reports/local/probe' },
    browser: { type: 'string', default: defaultBrowser },
  },
});
if (values.url)
  assert.ok(
    ['http:', 'https:'].includes(new URL(values.url).protocol),
    'Client probe requires HTTP(S)',
  );
const manifest = await verifyReference();
const digest = (bytes) => createHash('sha256').update(bytes).digest('hex');
const provenance = JSON.parse(
  await readFile(path.join(root, manifest.snapshotDirectory, 'exports/provenance.json')),
);
const output = path.resolve(root, values.output);
await mkdir(output, { recursive: true });
const report = {
  schemaVersion: 1,
  status: 'failed',
  buildHash: manifest.buildHash,
  manifestSha256: digest(await readFile(path.join(root, 'reference/client-manifest.json'))),
  timestamp: new Date().toISOString(),
  node: process.version,
  stages: [],
  exports: [],
  limitations: [
    'The probe only observes original code; it supplies no world, inventory or ready state.',
    'Assembler remains a placeholder; drop-chance ABI is not called until recovered.',
  ],
};
let browser, host;
try {
  if (!values.url) host = await startWorldHost({ staticOnly: true });
  browser = await launchBrowser(values.browser, {
    allowedHosts: values.url ? [new URL(values.url).hostname] : [],
  });
  report.browserVersion = browser.version();
  const observed = await observedPage(browser, values.url || host.url);
  const { page, context } = observed;
  report.stages.push('original-runtime-initialized');
  for (const entry of provenance.files) {
    const samples = [];
    for (let pass = 0; pass < 2; ++pass) {
      samples.push(
        await page.evaluate(
          ({ functionName, maximum }) => {
            const fn = Module[functionName];
            if (typeof fn !== 'function') throw new Error(`Missing export ${functionName}`);
            const pointer = fn();
            if (!Number.isInteger(pointer) || pointer <= 0 || pointer >= Module.HEAPU8.length)
              throw new Error('Invalid export pointer');
            const stop = Math.min(Module.HEAPU8.length, pointer + maximum);
            let end = pointer;
            while (end < stop && Module.HEAPU8[end] !== 0) end++;
            if (end === stop) throw new Error('Export string exceeds bound or has no terminator');
            // slice creates an owned copy, even when the next call reuses Wasm memory.
            return { pointer, bytes: Array.from(Module.HEAPU8.slice(pointer, end)) };
          },
          { functionName: entry.function, maximum: 8 * 1024 * 1024 },
        ),
      );
    }
    const bytes = Buffer.from(samples[0].bytes);
    assert.deepEqual(
      bytes,
      Buffer.from(samples[1].bytes),
      `${entry.function}: repeated extraction differs`,
    );
    const expected = await readFile(path.join(root, manifest.snapshotDirectory, entry.path));
    const normalized = bytes.at(-1) === 10 ? bytes : Buffer.concat([bytes, Buffer.from('\n')]);
    assert.deepEqual(
      normalized,
      expected,
      `${entry.function}: original export differs from reference`,
    );
    await writeFile(path.join(output, path.basename(entry.path)), normalized);
    report.exports.push({
      function: entry.function,
      wasmExport: entry.wasmExport,
      pointer: samples[0].pointer,
      rawBytes: bytes.length,
      archivedBytes: normalized.length,
      finalNewlineAdded: normalized.length !== bytes.length,
      sha256: digest(normalized),
      records: entry.records,
      repeated: true,
      status: entry.status,
    });
  }
  report.runtime = await readRuntime(page);
  report.externalRequests = observed.external;
  report.errors = observed.errors;
  const module = new WebAssembly.Module(
    await readFile(path.join(root, manifest.snapshotDirectory, 'client.wasm')),
  );
  report.imports = WebAssembly.Module.imports(module);
  assert.equal(report.errors.length, 0, 'Original client raised an error');
  assert.equal(report.runtime.observer.dropped, 0, 'Probe event retention exhausted');
  await page.screenshot({ path: path.join(output, 'original-client.png') });
  await context.close();
  report.stages.push('exports-replayed-and-compared');
  report.status = 'passed';
} catch (error) {
  report.failure = {
    message: error.message,
    stack: error.stack,
    stage: report.stages.at(-1) ?? 'launch',
  };
  process.exitCode = 1;
} finally {
  await browser?.close();
  await host?.close();
  await writeFile(path.join(output, 'report.json'), JSON.stringify(report, null, 2) + '\n');
  console.log(`${report.status}: ${path.join(output, 'report.json')}`);
}
