// Execute the frozen Plinko sender and result consumer with C++ writer fixtures.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { runtimeLayout as layout } from './runtime-layout.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const program = path.resolve(process.argv[2] ?? path.join(root, 'build/world/native/world_plinko_wire_test'));
const output = path.resolve(process.argv[3] ?? path.join(root, 'reports/local/plinko/protocol.json'));
const fixtures = JSON.parse(execFileSync(program, ['--emit-fixtures'], { encoding: 'utf8' }));
const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const original = fs.readFileSync(path.join(root, layout.source));
assert.equal(sha(original), layout.wasmSha256);
function leb(value) {
  const result = [];
  do {
    const byte = value & 127;
    value = Math.floor(value / 128);
    result.push(byte | (value ? 128 : 0));
  } while (value);
  return Buffer.from(result);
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
const exportsAdded = { ctor: 1514, request: 725, dispatch: 2418, available: 1221, profile: 2545 };
const unchangedSections = [];
const harness = Buffer.concat([original.subarray(0, 8), ...sections(original).map(section => {
  if (section.id !== 7) {
    unchangedSections.push({ section: section.id, sha256: sha(section.body) });
    return section.whole;
  }
  const cursor = { value: 0 }, count = readLeb(section.body, cursor);
  const added = Object.entries(exportsAdded).map(([name, index]) => {
    const text = Buffer.from('probe_' + name);
    return Buffer.concat([leb(text.length), text, Buffer.from([0]), leb(index)]);
  });
  const body = Buffer.concat([leb(count + added.length), section.body.subarray(cursor.value), ...added]);
  return Buffer.concat([Buffer.from([7]), leb(body.length), body]);
})]);
assert.deepEqual(sections(harness).filter(s => s.id !== 7).map(s => ({ section: s.id, sha256: sha(s.body) })),
  unchangedSections);
const module = await WebAssembly.compile(harness);
let e;
const importsInvoked = [];
const inert = new Set([4614215, 4614309, 4632807, 4624894, 4624956, 4625006,
  4626668, 4626717, 4626764, 4626812, 4632879, 4633018]);
const imports = {};
for (const item of WebAssembly.Module.imports(module)) {
  assert.equal(item.kind, 'function');
  imports[item.module] ??= {};
  imports[item.module][item.name] = (...args) => {
    importsInvoked.push({ name: item.module + '.' + item.name, args });
    if (item.module === 'a' && item.name === 'Ka') {
      new Uint8Array(e.Nf.buffer).copyWithin(args[0], args[1], args[1] + args[2]);
      return 0;
    }
    if (item.module === 'a' && item.name === 'Ga' && args[1] === 4) {
      new DataView(e.Nf.buffer).setUint32(args[0], 1337, true);
      return 0;
    }
    if (item.module === 'a' && item.name === 'a' && args[0] === 4632952) {
      const text = Buffer.from('en-US\0'), at = e.Qf(text.length);
      new Uint8Array(e.Nf.buffer).set(text, at);
      return at;
    }
    if (item.module === 'a' && ['a', 'c'].includes(item.name) && inert.has(args[0])) return 0;
    throw Error('Unexpected original import ' + item.module + '.' + item.name + ' ' + JSON.stringify(args));
  };
}
({ exports: e } = await WebAssembly.instantiate(module, imports));
const view = () => new DataView(e.Nf.buffer);
const get = at => view().getUint32(at, true);
const owner = 5440336;
e.probe_ctor(owner + 8);
view().setUint8(5440332, 1);
// f1633 seeds this native empty-table sentinel before the Plinko UI is used.
view().setUint32(5401432, 4430128, true);
for (const flag of [5662552, 5662553, 5662554, 5662544]) view().setUint8(flag, 1);
const scratch = e.Qf(65536);
function reader(input) {
  const at = scratch + 64;
  new Uint8Array(e.Nf.buffer).set(Buffer.concat([input, Buffer.from([127, 127, 127])]), at);
  view().setUint32(scratch, at, true);
  view().setUint32(scratch + 4, input.length + 3, true);
  view().setUint32(scratch + 8, 0, true); view().setUint32(scratch + 12, 0, true);
}
function profile(name) {
  const command = Buffer.from(fixtures['profile_' + name], 'hex'), cursor = { value: 0 };
  assert.equal(readLeb(command, cursor), 72);
  assert.equal(readLeb(command, cursor), command.length - cursor.value);
  const input = command.subarray(cursor.value);
  reader(input);
  e.probe_profile(scratch);
  assert.equal(get(scratch + 8), input.length);
}
profile('initial');
const multipliers = Array.from({ length: 17 }, (_, i) => view().getFloat64(4430144 + i * 8, true));
assert.deepEqual(multipliers, [500, 20, 5, 3, 2, 0, 1, 1, 1, 1, 1, 0, 2, 3, 5, 20, 500]);
const requests = [];
const initialQueueLength = get(owner + 1416);
for (const [id, rarity] of [[0, 0], [1, 7], [2, 0], [3, 0]]) {
  view().setUint16(scratch + 16, 75 | (rarity << 8), true);
  view().setUint32(scratch, scratch + 16, true);
  view().setUint32(scratch + 4, scratch + 32, true);
  view().setUint32(scratch + 8, scratch + 36, true);
  e.probe_request(scratch);
  assert.equal(get(owner + 1416), initialQueueLength + id + 1);
  const message = get(get(owner + 1424) + (initialQueueLength + id) * 16 + 8);
  const command = Buffer.from(new Uint8Array(e.Nf.buffer, get(message + 24), get(message + 16)));
  assert.deepEqual(command, Buffer.concat([Buffer.from([12]), leb(id), Buffer.from([75, rarity])]));
  requests.push({ roll: id, rarity, commandHex: command.toString('hex') });
}
assert.equal(e.probe_available(75), 997);
assert.equal(e.probe_available(75 | (7 << 8)), 999);
function pending(id) {
  for (let index = 0; index < get(5401444); ++index) {
    const entry = get(5401436) + index * 88;
    if (view().getUint8(get(5401432) + index) < 128 && get(entry) === id) return entry;
  }
  throw Error('Native pending roll not found: ' + id);
}
const samples = [];
for (const [name, id, expectedPath, rarity, payout] of [
  ['jackpot', 0, 0, 0, 500], ['super', 1, 0x8000, 7, 20],
  ['loss', 2, 31, 0, 0], ['rejected', 3, null, 0, 0],
]) {
  const command = Buffer.from(fixtures[name], 'hex');
  // f5145 dispatches already-observed reliable sequences with skip-effects=1.
  // Retained replies must use that native path without completing a roll twice.
  const entryBefore = pending(id);
  const before = Buffer.from(new Uint8Array(e.Nf.buffer, entryBefore, 88));
  reader(command);
  e.probe_dispatch(owner, scratch, 1);
  assert.equal(get(scratch + 8), command.length);
  assert.deepEqual(Buffer.from(new Uint8Array(e.Nf.buffer, pending(id), 88)), before);
  reader(command);
  e.probe_dispatch(owner, scratch, 0);
  assert.equal(get(scratch + 8), command.length);
  const entry = pending(id);
  assert.equal(view().getUint8(entry + 56), 1);
  assert.equal(get(entry + 8), id);
  assert.equal(view().getUint8(entry + 14), expectedPath === null ? 0 : 1);
  if (expectedPath !== null) assert.equal(view().getUint16(entry + 12, true), expectedPath);
  const payouts = Array.from({ length: 10 }, (_, i) => get(entry + 16 + i * 4));
  assert.deepEqual(payouts, Array.from({ length: 10 }, (_, i) => i === rarity ? payout : 0));
  const completed = Buffer.from(new Uint8Array(e.Nf.buffer, entry, 88));
  reader(command);
  e.probe_dispatch(owner, scratch, 1);
  assert.equal(get(scratch + 8), command.length);
  assert.deepEqual(Buffer.from(new Uint8Array(e.Nf.buffer, pending(id), 88)), completed);
  profile(name === 'rejected' ? 'loss' : name);
  const available = [e.probe_available(75), e.probe_available(75 | (7 << 8))];
  assert.deepEqual(available, [name === 'rejected' ? 998 : 997, 999]);
  samples.push({ name, roll: id, path: expectedPath, payouts, available,
    commandHex: command.toString('hex') });
}
// The profile already includes winnings; f1221 withholds these until the native
// landing animation removes its pending roll. This proves the ten fields are payouts.
assert.equal(e.probe_available(75), 998);
assert.equal(e.probe_available(75 | (7 << 8)), 999);
const report = { buildHash: layout.buildHash, wasmSha256: sha(original),
  method: 'Export-section-only instrumentation. Original f725 sender, f2418 case61, f2545 profile reader and f1221 pending-payout inventory consumer execute unchanged code with C++ writer fixtures and four concurrent rolls.',
  exportsAdded, unchangedSections, importsInvoked, multipliers, requests, samples, passed: true };
fs.mkdirSync(path.dirname(output), { recursive: true });
fs.writeFileSync(output, JSON.stringify(report, null, 2) + '\n');
console.log('Original Plinko sender/result/inventory consumers: passed');
