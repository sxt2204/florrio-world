// Execute the frozen profile/settings readers with C++ writer fixtures. Only
// additional exports are introduced; original code, data and imports are retained.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { runtimeLayout as layout } from './runtime-layout.mjs';

const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const original = fs.readFileSync(layout.source);
assert.equal(sha(original), layout.wasmSha256);
const fixtures = JSON.parse(execFileSync(
  path.resolve('build/world/native/world_bonus_test'), ['--emit-fixtures'], { encoding: 'utf8' }));
const leb = value => {
  const bytes = [];
  do {
    const byte = value & 127;
    value = Math.floor(value / 128);
    bytes.push(byte | (value ? 128 : 0));
  } while (value);
  return Buffer.from(bytes);
};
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
const harness = Buffer.concat([original.subarray(0, 8), ...sections(original).map(section => {
  if (section.id !== 7) return section.whole;
  const cursor = { value: 0 }, count = readLeb(section.body, cursor);
  const added = Object.entries({ profile: 2545, dispatch: 2418 }).map(([key, index]) => {
    const name = Buffer.from('probe_' + key);
    return Buffer.concat([leb(name.length), name, Buffer.from([0]), leb(index)]);
  });
  const body = Buffer.concat([leb(count + added.length), section.body.subarray(cursor.value), ...added]);
  return Buffer.concat([Buffer.from([7]), leb(body.length), body]);
})]);
const hashes = bytes => sections(bytes).filter(s => s.id !== 7)
  .map(s => ({ section: s.id, sha256: sha(s.body) }));
assert.deepEqual(hashes(harness), hashes(original));
const module = await WebAssembly.compile(harness);
let e;
const imports = {};
const inertSelectors = [4614215, 4614309, 4632807, 4624894, 4624956, 4625006,
  4626668, 4626717, 4626764, 4626812];
const importsInvoked = [];
for (const item of WebAssembly.Module.imports(module)) {
  assert.equal(item.kind, 'function');
  imports[item.module] ??= {};
  imports[item.module][item.name] = (...args) => {
    importsInvoked.push({ name: item.module + '.' + item.name, args });
    if (item.module === 'a' && item.name === 'Ka') {
      new Uint8Array(e.Nf.buffer).copyWithin(args[0], args[1], args[1] + args[2]);
      return 0;
    }
    if (item.module === 'a' && ['a', 'c'].includes(item.name) &&
        inertSelectors.includes(args[0])) return 0;
    if (item.module === 'a' && item.name === 'La') {
      const data = new DataView(e.Nf.buffer), chunks = [];
      for (let index = 0; index < args[2]; ++index) {
        const at = args[1] + index * 8;
        chunks.push(Buffer.from(e.Nf.buffer, data.getUint32(at, true),
          data.getUint32(at + 4, true)).toString());
      }
      throw new Error('Original diagnostic: ' + chunks.join(''));
    }
    throw new Error('Unexpected original import ' + item.module + '.' + item.name + ' ' + JSON.stringify(args));
  };
}
({ exports: e } = await WebAssembly.instantiate(module, imports));
const reader = e.Qf(16);
const context = e.Qf(65536), network = e.Qf(65536);
new Uint8Array(e.Nf.buffer).fill(0, context, context + 65536);
new Uint8Array(e.Nf.buffer).fill(0, network, network + 65536);
new DataView(e.Nf.buffer).setUint32(context + 1388, network, true);
const samples = [];
function dispatch(name) {
  const command = Buffer.from(fixtures[name], 'hex');
  const cursor = { value: 0 };
  const opcode = readLeb(command, cursor);
  const length = readLeb(command, cursor);
  assert.equal(command.length - cursor.value, length);
  const input = opcode === 72 ? command.subarray(cursor.value) : command;
  const pointer = e.Qf(input.length + 3);
  new Uint8Array(e.Nf.buffer).set(Buffer.concat([input, Buffer.from([127, 127, 127])]), pointer);
  const data = new DataView(e.Nf.buffer);
  data.setUint32(reader, pointer, true);
  data.setUint32(reader + 4, input.length + 3, true);
  data.setUint32(reader + 8, 0, true);
  data.setUint32(reader + 12, 0, true);
  if (opcode === 72) e.probe_profile(reader);
  else {
    assert.ok([43, 90].includes(opcode));
    e.probe_dispatch(context, reader, 0);
  }
  const consumed = new DataView(e.Nf.buffer).getUint32(reader + 8, true);
  assert.equal(consumed, input.length, name + ' consumed exactly the C++ command');
}
dispatch('initialize');
for (const streak of [1, 6, 7, 0]) {
  dispatch('profile' + streak);
  const data = new DataView(e.Nf.buffer);
  const actual = { present: data.getUint8(5661264), timestamp: data.getFloat64(5661256, true),
    streak: data.getUint32(5661280, true) };
  assert.equal(actual.present, streak ? 1 : 0);
  if (streak) assert.equal(actual.timestamp, 1_800_000_000.25);
  assert.equal(actual.streak, streak);
  samples.push({ name: 'profile' + streak, ...actual });
}
for (const enabled of [false, true, false]) {
  dispatch('auto' + Number(enabled));
  const actual = new DataView(e.Nf.buffer).getUint8(6244116);
  assert.equal(actual, Number(enabled));
  samples.push({ name: 'auto' + Number(enabled), actual });
}
const report = {
  schemaVersion: 1, buildHash: layout.buildHash, wasmSha256: sha(original),
  method: 'Export-only instrumentation; original f2545 profile reader and f2418 settings dispatcher executed against C++ writer fixtures. Dispatcher context and network state are isolated zero-initialized allocations; storage imports are inert. No UI, socket or main loop executed.',
  unchangedSections: hashes(original), inertSelectors, importsInvoked, samples, passed: true,
};
const output = path.resolve(process.env.WORLD_BONUS_PROTOCOL_OUTPUT ||
  'reports/local/bonus/protocol.json');
fs.mkdirSync(path.dirname(output), { recursive: true });
fs.writeFileSync(output, JSON.stringify(report, null, 2) + '\n');
console.log('Original Bonus profile/settings readers: passed');
