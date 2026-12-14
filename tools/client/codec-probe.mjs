import assert from 'node:assert/strict';
import path from 'node:path';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { createHash } from 'node:crypto';
import { codec } from './protocol.mjs';
import { codecLayout } from './runtime-layout.mjs';
import { root, verifyReference } from './verify.mjs';

// Invoke only the frozen codec functions, using owned scratch buffers. These
// calls never touch a live socket's state or supply state to the game/UI.
const manifest = await verifyReference();
const initial = [codec.client_tx_initial, codec.client_rx_initial];
const operations = [
  { name: 'encode_client', slot: codecLayout.clientCodecSlot, flag: 0, liveBridge: true },
  { name: 'decode_client', slot: codecLayout.clientCodecSlot, flag: 1, liveBridge: false },
  { name: 'decode_server', slot: codecLayout.serverCodecSlot, flag: 1, liveBridge: true },
  { name: 'encode_server', slot: codecLayout.serverCodecSlot, flag: 0, liveBridge: false },
];
const makeBytes = (opcode, length) =>
  Array.from({ length }, (_, i) => (i ? (i * 73 + length * 19) & 255 : opcode));
const cases = [];
for (const operation of operations) {
  for (let opcode = 0; opcode < 100; opcode++) {
    cases.push({
      operation: operation.name,
      chain: `opcode-${opcode}`,
      input: makeBytes(opcode, 17),
      valid: true,
    });
  }
  for (const length of [0, 1, 2, 4, 5, 257, 4097]) {
    cases.push({
      operation: operation.name,
      chain: `length-${length}`,
      input: makeBytes(5, length),
      valid: length > 0,
    });
  }
  for (const [index, opcode] of [48, 5, 3, 1, 64, 4, 66, 99, 0, 67, 2, 65, 5].entries()) {
    cases.push({
      operation: operation.name,
      chain: 'ordered-frames',
      input: makeBytes(opcode, index % 3 ? 19 : 1),
      valid: true,
    });
  }
  for (const opcode of [100, 101, 127, 128, 255]) {
    cases.push({
      operation: operation.name,
      chain: `outside-table-${opcode}`,
      input: makeBytes(opcode, 5),
      valid: false,
    });
  }
}
const output = path.join(root, 'docs/protocol/fixtures');
const specification = `protocol/builds/${manifest.buildHash.slice(0, 8)}.json`;
const report = {
  schemaVersion: 1,
  status: 'failed',
  buildHash: manifest.buildHash,
  timestamp: new Date().toISOString(),
  manifestSha256: createHash('sha256')
    .update(await readFile(path.join(root, 'reference/client-manifest.json')))
    .digest('hex'),
  wasmSha256: manifest.files.find((f) => f.path.endsWith('/client.wasm')).sha256,
  producer: 'tools/client/codec-probe.mjs',
  specification,
  specSha256: createHash('sha256').update(await readFile(path.join(root, specification))).digest('hex'),
  operations,
  initialState: initial,
  source: {
    struct: { payload: 0, length: 4, states: 8, inverse: 12 },
    states: { clientTx: 0, clientRx: 4 },
    functions: [5109, 6972, 2272, 4401, 5956, 2451],
    evidence: 'reference/52618cae/evidence/codec/codec-facts.json',
  },
  limitations: [
    'Original functions are called through their existing exported table in an isolated WebAssembly instance; no constructors, main, browser, socket or imported function is invoked.',
    'Empty frames and opcode >= 100 are observations only: the local service deliberately rejects them before advancing codec state.',
    'The inverse branches are original implementation branches invoked as controlled probes, not observations of official server traffic.',
  ],
};
try {
  const source = await readFile(path.join(root, 'reference', manifest.buildHash.slice(0, 8), 'client.wasm'));
  assert.equal(createHash('sha256').update(source).digest('hex'), report.wasmSha256);
  const module = await WebAssembly.compile(source);
  const imports = {};
  report.runtime = { engine: 'WebAssembly', node: process.version };
  report.importCalls = [];
  for (const item of WebAssembly.Module.imports(module)) {
    assert.equal(item.kind, 'function');
    imports[item.module] ??= {};
    imports[item.module][item.name] = () => {
      report.importCalls.push(item.module + '.' + item.name);
      throw new Error('Unexpected original import ' + report.importCalls.at(-1));
    };
  }
  const { exports: e } = await WebAssembly.instantiate(module, imports);
  const table = e[codecLayout.tableExport];
  assert.ok(table instanceof WebAssembly.Table,
    `Missing original exported function table ${codecLayout.tableExport}`);
  const stateByChain = new Map();
  const hex = bytes => Buffer.from(bytes).toString('hex');
  report.samples = cases.map(test => {
    const op = operations.find(x => x.name === test.operation);
    const key = `${test.operation}/${test.chain}`;
    const before = stateByChain.get(key) ?? initial;
    const payload = e.Qf(Math.max(1, test.input.length));
    const states = e.Qf(8);
    const argument = e.Qf(16);
    try {
      new Uint8Array(e.Nf.buffer).set(test.input, payload);
      new Uint32Array(e.Nf.buffer).set(before, states >>> 2);
      new Uint32Array(e.Nf.buffer).set([payload, test.input.length, states, op.flag], argument >>> 2);
      table.get(op.slot)(argument);
      const after = Array.from(new Uint32Array(e.Nf.buffer, states, 2));
      stateByChain.set(key, after);
      return {
        operation: test.operation,
        chain: test.chain,
        acceptedByLocalPolicy: test.valid,
        inputHex: hex(test.input),
        outputHex: hex(new Uint8Array(e.Nf.buffer, payload, test.input.length)),
        before,
        after,
      };
    } finally {
      e.Pf(argument);
      e.Pf(states);
      e.Pf(payload);
    }
  });
  assert.equal(report.samples.length, cases.length);
  assert.deepEqual(report.importCalls, []);
  report.status = 'passed';
} catch (error) {
  report.failure = { message: error.message, stack: error.stack };
  process.exitCode = 1;
} finally {
  const localReport = path.join(root, 'reports/local/codec-probe');
  await mkdir(localReport, { recursive: true });
  await writeFile(path.join(localReport, 'report.json'), JSON.stringify(report, null, 2) + '\n');
  if (report.status === 'passed') {
    await mkdir(output, { recursive: true });
    await writeFile(
      path.join(output, 'codec-original.json'),
      JSON.stringify(report, null, 2) + '\n',
    );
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
    await writeFile(
      path.join(output, 'codec-original.tsv'),
      '# Original Wasm codec samples; regenerate with tools/client/codec-probe.mjs\n' +
        rows.join('\n') +
        '\n',
    );
  }
  console.log(`${report.status}: ${report.samples?.length ?? 0} original codec samples`);
}
