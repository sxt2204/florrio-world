import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseWat } from '../protocol/wat.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const sourcePath = 'reference/52618cae/client.wasm';
const source = fs.readFileSync(path.join(root, sourcePath));
const sha256 = bytes => createHash('sha256').update(bytes).digest('hex');
assert.equal(sha256(source),
  '049ab99c570f9209b7b4ebfdd3f772c05751bebf1ab0fb78618e40c376262f42');

function leb(value) {
  const bytes = [];
  do {
    const byte = value & 127;
    value = Math.floor(value / 128);
    bytes.push(byte | (value ? 128 : 0));
  } while (value);
  return Buffer.from(bytes);
}

function readLeb(bytes, cursor) {
  let value = 0, shift = 0, byte;
  do {
    byte = bytes[cursor.value++];
    value += (byte & 127) * 2 ** shift;
    shift += 7;
  } while (byte & 128);
  return value;
}

function sections(bytes) {
  const result = [];
  for (const cursor = { value: 8 }; cursor.value < bytes.length;) {
    const start = cursor.value, id = bytes[cursor.value++], size = readLeb(bytes, cursor);
    const body = bytes.subarray(cursor.value, cursor.value + size);
    cursor.value += size;
    result.push({ id, body, whole: bytes.subarray(start, cursor.value) });
  }
  return result;
}

// Export-only instrumentation preserves every shipped instruction and data byte.
const exportsAdded = { dispatch: 2418, specialDrop: 2371, ctor: 1514, world: 1568 };
const harness = Buffer.concat([source.subarray(0, 8), ...sections(source).map(section => {
  if (section.id !== 7) return section.whole;
  const cursor = { value: 0 }, count = readLeb(section.body, cursor);
  const added = Object.entries(exportsAdded).map(([name, index]) => {
    const text = Buffer.from('probe_' + name);
    return Buffer.concat([leb(text.length), text, Buffer.from([0]), leb(index)]);
  });
  const body = Buffer.concat([leb(count + added.length),
    section.body.subarray(cursor.value), ...added]);
  return Buffer.concat([Buffer.from([7]), leb(body.length), body]);
})]);
assert.deepEqual(
  sections(harness).filter(section => section.id !== 7).map(section => sha256(section.whole)),
  sections(source).filter(section => section.id !== 7).map(section => sha256(section.whole)));
const module = await WebAssembly.compile(harness);
const imports = {}, importCalls = [];
const inertAsmConstants = new Set([
  4614215, 4614309, 4632807, 4624956, 4625006, 4626668, 4626717, 4626764, 4626812,
]);
let e, replayingWorld = false;
for (const item of WebAssembly.Module.imports(module)) {
  assert.equal(item.kind, 'function');
  imports[item.module] ??= {};
  imports[item.module][item.name] = (...args) => {
    importCalls.push({ name: item.module + '.' + item.name, args });
    if (replayingWorld && item.module === 'a' && item.name === 'Ka') {
      new Uint8Array(e.Nf.buffer).copyWithin(args[0], args[1], args[1] + args[2]);
      return 0;
    }
    if (replayingWorld && item.module === 'a' && ['a', 'c'].includes(item.name) &&
        inertAsmConstants.has(args[0])) return 0;
    throw new Error('Unexpected original import ' + JSON.stringify(importCalls.at(-1)));
  };
}
({ exports: e } = await WebAssembly.instantiate(module, imports));
const bytes = () => new Uint8Array(e.Nf.buffer);
const view = () => new DataView(e.Nf.buffer);
const get = address => view().getUint32(address, true);
const put = (address, value) => view().setUint32(address, value, true);
const alloc = length => {
  const address = e.Qf(length);
  bytes().fill(0, address, address + length);
  return address;
};
const world = alloc(4096), renderer = alloc(65536), reader = alloc(16), input = alloc(16);
put(world + 1388, renderer);
function resetReader(length) {
  put(reader, input);
  put(reader + 4, length);
  put(reader + 8, 0);
  put(reader + 12, 0);
}

const unlock = [];
for (const regionHandle of [32771, 65539, 98307, 0xffffffff]) {
  for (const granted of [false, true, false]) {
    const key = (granted ? regionHandle : ~regionHandle) >>> 0;
    bytes()[input] = 52;
    put(input + 1, ((key << 17) | (key >>> 15)) >>> 0);
    resetReader(5);
    e.probe_dispatch(world, reader, 0);
    const state = { regionHandle, granted, storedKey: get(renderer + 25040),
      present: bytes()[renderer + 25044], bytesRead: get(reader + 8) };
    assert.equal(state.storedKey, key);
    assert.equal(state.present, 1);
    assert.equal(state.bytesRead, 5);
    assert.equal(state.storedKey === regionHandle && Boolean(state.present), granted);
    unlock.push(state);
  }
}
const drop = alloc(3);
bytes()[input] = 0;
resetReader(1);
e.probe_specialDrop(reader, drop, 1);
assert.equal(bytes()[drop], 0);
assert.equal(bytes()[drop + 2], 1);
assert.equal(get(reader + 8), 1);
assert.deepEqual(importCalls, []);
const decoderImportCalls = importCalls.slice();

// The snapshot consumer passes queueWorld+8 into the command dispatcher.
// Use its complete framing to catch incorrect owner offsets and stale effects.
replayingWorld = true;
const queueWorld = alloc(65536), snapshotRenderer = alloc(65536);
e.probe_ctor(queueWorld + 8);
put(queueWorld + 1396, snapshotRenderer);
function fixedU32(value) {
  const result = Buffer.alloc(4);
  result.writeUInt32LE(((value << 17) | (value >>> 15)) >>> 0);
  return result;
}
function snapshot(tick, key) {
  const body = Buffer.from([0, 0, 0, 0, 0, 0, 0]);
  return Buffer.concat([Buffer.from([1, 1]), leb(tick), leb(0), leb(body.length),
    body, Buffer.alloc(2), leb(tick + 1), Buffer.from([52]), fixedU32(key), Buffer.alloc(4)]);
}
function enqueue(packet) {
  const body = packet.subarray(2), queue = alloc(12), payload = alloc(body.length + 1);
  bytes().set(body, payload);
  put(queue, payload);
  put(queue + 4, body.length);
  put(queue + 8, 0x80000000 | (body.length + 1));
  put(queueWorld + 1840, 1);
  put(queueWorld + 1844, 1);
  put(queueWorld + 1848, queue);
  bytes()[queueWorld + 1864] = 0;
  e.probe_world(queueWorld);
  assert.equal(get(queueWorld + 1840), 0);
}
const snapshotSamples = [];
for (const [name, tick, key, expectedKey] of [
  ['baseline-revokes', 1, ~32771 >>> 0, ~32771 >>> 0],
  ['pickup-grants', 2, 32771, 32771],
  ['duplicate-does-not-revoke', 2, ~32771 >>> 0, 32771],
  ['old-tick-does-not-revoke', 1, ~32771 >>> 0, 32771],
  ['new-tick-revokes', 3, ~32771 >>> 0, ~32771 >>> 0],
]) {
  const packet = snapshot(tick, key);
  enqueue(packet);
  const observed = { name, tick, key, expectedKey, packetHex: packet.toString('hex'),
    maxTick: get(queueWorld + 1352), storedKey: get(snapshotRenderer + 25040),
    present: bytes()[snapshotRenderer + 25044] };
  assert.equal(observed.storedKey, expectedKey);
  assert.equal(observed.present, 1);
  snapshotSamples.push(observed);
}
const snapshotImports = Object.entries(Object.groupBy(importCalls, call => call.name))
  .map(([name, calls]) => ({ name, count: calls.length }));
const snapshotAsmConstants = [...new Set(importCalls
  .filter(call => ['a.a', 'a.c'].includes(call.name)).map(call => call.args[0]))].sort((a, b) => a - b);

const wat = parseWat(execFileSync('wasm2wat', ['--no-debug-names', '-'], {
  input: source, encoding: 'utf8', maxBuffer: 128 * 1024 * 1024,
}));
function instructions(index) {
  return wat.funcs.get(index).split('\n').slice(1)
    .map(line => line.replace(/\s*\(;.*?;\)|\s*;;.*$/g, '').trim())
    .filter(line => line && !line.startsWith('(local '))
    .map(line => line.endsWith(')') && line.split(')').length > line.split('(').length
      ? line.slice(0, -1) : line);
}
function site(fn, begin, end, required) {
  const body = instructions(fn).slice(begin, end);
  for (const sequence of required) {
    const at = body.join('\n').indexOf(sequence.join('\n'));
    assert.ok(at >= 0, `Original f${fn}:${begin}..${end} changed: ${sequence.join(' / ')}`);
  }
  return { function: fn, instructionRange: [begin, end], sha256: sha256(body.join('\n')),
    checkedSequences: required };
}
const evidence = {
  mapUnlock: site(2418, 19193, 19277, [
    ['i32.load offset=1388', 'local.tee 0', 'i32.const 25040', 'i32.add'],
    ['local.get 1', 'i32.const 15', 'i32.rotl', 'i32.store'],
    ['local.get 0', 'i32.const 1', 'i32.store8 offset=25044'],
  ]),
  snapshotDispatchOwner: site(1568, 25, 29, [
    ['local.get 0', 'i32.const 8', 'i32.add', 'local.set 25'],
  ]),
  snapshotDispatchSequence: site(1568, 62543, 62561, [
    ['local.get 4', 'i32.const 1', 'i32.sub', 'local.get 26', 'i32.le_u', 'local.set 2'],
    ['local.get 25', 'local.get 3', 'local.get 2', 'call 2418'],
  ]),
  minimapGate: site(2242, 8232, 8256, [
    ['i32.const 25044', 'i32.add', 'i32.load8_u'],
    ['local.get 3', 'i32.load', 'i32.load offset=28', 'i32.eq', 'i32.and'],
    ['i32.load offset=340', 'i32.load8_u offset=133'],
  ]),
  mapLabel: site(5356, 2471, 2485, [['i64.const 38655086895', 'call 386']]),
  changingFlag: site(3969, 3618, 3623,
    [['local.get 13', 'i32.load8_u offset=40', 'i32.const 1', 'i32.and', 'select']]),
  changingDecoder: site(1568, 34297, 34351, [
    ['local.get 10', 'call 1065', 'local.set 4'],
    ['i32.load8_u', 'i32.const 1', 'i32.and', 'local.set 1'],
    ['local.get 4', 'local.get 1', 'i32.store8 offset=40'],
  ]),
  changingLabel: site(3969, 3789, 3791, [['i64.const 64424901932', 'call 399']]),
  lightSources: site(2421, 11525, 11688, [
    ['f32.const 0x1.9p+7', 'local.set 27'],
    ['i32.load8_u offset=57', 'i32.const 2', 'i32.and', 'br_if 0'],
    ['i32.load offset=100', 'local.tee 0', 'if', 'f32.const 0x1.2cp+7'],
    ['i32.const 55', 'i32.ne', 'br_if 0', 'f32.const 0x1.f4p+10'],
    ['i32.const 100', 'i32.mul', 'i32.const 200', 'i32.add'],
    ['i32.load8_u offset=36', 'br_if 0', 'f32.const 0x1.9p+4'],
    ['f32.load offset=92', 'f32.mul', 'f32.add'],
    ['i32.load8_u offset=12', 'i32.eqz', 'br_if 1'],
  ]),
  lightCircle: site(2421, 17891, 17918, [
    ['f32.load offset=12', 'local.set 29'],
    ['local.get 28', 'local.get 29', 'f32.const 0x1.9p+4', 'f32.add', 'f32.mul'],
  ]),
};
const report = {
  schema: 'world.pyramid-protocol-audit/2',
  buildHash: '52618caec8c835bda88ce34c17aa6214ef3f7f84',
  source: { path: sourcePath, sha256: sha256(source) },
  method: 'Original Wasm with export-only instrumentation; direct command/drop decoders invoke no imports. Snapshot replay invokes the original world constructor and consumer with inert environment imports; no main, browser or socket.',
  exportsAdded, importCalls: decoderImportCalls, unlock,
  serverCommands: { map_unlock: 52 },
  serverPayloads: { map_unlock: ['I'] },
  entityFields: { map_changing: { id: 41, type: 'B' } },
  mapUnlockTarget: 'u32(u32(regionComponent)+28), the region entity handle; regionComponent+28 is the independent maze seed.',
  snapshotReplay: {
    dispatcherWorldOffset: 8, rendererOwnerFromQueueWorld: 1396,
    rendererOwnerFromDispatchWorld: 1388, samples: snapshotSamples,
    imports: snapshotImports, inertAsmConstants: snapshotAsmConstants,
  },
  mapDrop: { outerVariant: 1, specialEnum: bytes()[drop],
    storedVariant: bytes()[drop + 2], payloadHex: '0100', specialPayloadBytesRead: get(reader + 8) },
  nativeLight: {
    playerBase: 200, summonBase: 150, uncollectedDropBase: 25, portalBase: 200,
    bulbBaseByRarity: [200, 300, 400, 500, 600, 700, 800, 900, 2000, 2000],
    radius: 'base + interpolatedBodyRadius * radiusComponent[92]',
    drawnRadius: '(radius + 25) * lightAnimationMultiplier',
    cache: { controls: 5319092, entries: 5319096, count: 5319100, mask: 5319104,
      entryBytes: 28, handle: 0, x: 4, y: 8, radius: 12, animationMultiplier: 16,
      present: 20, alpha: 24 },
  },
  evidence,
  limitations: [
    'Light constants and renderer consumers are source-checked; this probe does not execute the full scene renderer.',
    'Light radius is independent of the effects render multiplier and of Bulb aggro range.',
    'Complementing the region entity handle revokes this handle match; command52 itself has no clear-present operation.',
  ],
};
const serialized = JSON.stringify(report, null, 2) + '\n';
const args = process.argv.slice(2);
if (args.length === 2 && args[0] === '--output') {
  fs.writeFileSync(path.resolve(args[1]), serialized);
} else if (args.length === 2 && args[0] === '--check') {
  assert.equal(fs.readFileSync(path.resolve(args[1]), 'utf8'), serialized);
  console.log('Pyramid original-client unlock, Map, warning and light evidence matches');
} else {
  assert.equal(args.length, 0, 'Usage: pyramid-protocol-audit.mjs [--output|--check path]');
  process.stdout.write(serialized);
}
