// Execute unmodified native shop/profile readers with the C++ server writers.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { runtimeLayout as layout } from './runtime-layout.mjs';

const args = process.argv.slice(2);
if (args[0] === '--writer-fixtures') args.shift();
assert.ok(args.length <= 2, 'Expected a writer fixture executable and optional report path');
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const program = args[0] ? path.resolve(args[0]) : path.join(root, 'build/world/native/world_shop_wire_test');
const output = args[1] ? path.resolve(args[1]) : path.join(root, 'reports/local/shop/protocol.json');
const fixtures = JSON.parse(execFileSync(path.resolve(program), ['--emit-fixtures'], { encoding: 'utf8' }));
const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const original = fs.readFileSync(path.join(root, layout.source));
assert.equal(sha(original), layout.wasmSha256);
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
const exportsAdded = { ctor: 1514, world: 1568, profile: 2545 };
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
assert.deepEqual(sections(harness).filter(s => s.id !== 7).map(s => ({ section: s.id, sha256: sha(s.body) })), unchangedSections);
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
const world = e.Qf(65536), scratch = e.Qf(65536), singletonStorage = e.Qf(65536);
const view = () => new DataView(e.Nf.buffer);
new Uint8Array(e.Nf.buffer).fill(0, world, world + 65536);
new Uint8Array(e.Nf.buffer).fill(0, singletonStorage, singletonStorage + 65536);
e.probe_ctor(world + 8);
// The registry starts eight bytes into the queue owner. Native f1568 accesses
// registry+1388, which is world+1396 in this harness.
view().setUint32(world + 1396, singletonStorage, true);
function reader(input) {
  const at = scratch + 32, data = view();
  new Uint8Array(e.Nf.buffer).set(Buffer.concat([input, Buffer.from([127, 127, 127])]), at);
  data.setUint32(scratch, at, true); data.setUint32(scratch + 4, input.length + 3, true);
  data.setUint32(scratch + 8, 0, true); data.setUint32(scratch + 12, 0, true);
}
const rarities = [4, 4, 5, 5, 5, 6, 6, 6, 7, 7];
const expected = rarities.map((rarity, index) => [index + 2, rarity, index % 4]).flat();
const record = Buffer.from(fixtures.world, 'hex');
const zero = Buffer.alloc(4);
const body = Buffer.concat([leb(0), Buffer.from([0, 0]), Buffer.from(fixtures.full, 'hex'), record, zero]);
const packet = Buffer.concat([leb(1), leb(0), leb(body.length), body, Buffer.alloc(6)]);
const queue = e.Qf(12), input = e.Qf(packet.length + 1);
new Uint8Array(e.Nf.buffer).set(packet, input);
view().setUint32(queue, input, true); view().setUint32(queue + 4, packet.length, true);
view().setUint32(queue + 8, 0x80000000 | (packet.length + 1), true);
view().setUint32(world + 1840, 1, true); view().setUint32(world + 1844, 1, true);
view().setUint32(world + 1848, queue, true); view().setUint8(world + 1864, 0);
e.probe_world(world);
assert.equal(view().getUint32(world + 1840, true), 0);
const singleton = view().getUint32(world + 1396, true);
assert.deepEqual([...new Uint8Array(e.Nf.buffer, singleton + 20, 30)], expected);
assert.equal(view().getFloat64(singleton + 56, true), 1800000000.25);
const samples = [{ name: 'world-shop', offers: expected, deadline: 1800000000.25,
  recordHex: fixtures.world }];
for (const name of ['locked', 'unlocked']) {
  const command = Buffer.from(fixtures[name], 'hex'), cursor = { value: 0 };
  assert.equal(readLeb(command, cursor), 72);
  assert.equal(readLeb(command, cursor), command.length - cursor.value);
  const input = command.subarray(cursor.value);
  reader(input);
  e.probe_profile(scratch);
  assert.equal(view().getUint32(scratch + 8, true), input.length);
  assert.equal(view().getBigInt64(5650800, true), name === 'locked' ? 123456789n : 42n);
  assert.equal(view().getBigInt64(5650808, true), 987654321n);
  assert.equal(view().getUint8(5661254), name === 'locked' ? 1 : 0);
  if (name === 'locked') assert.deepEqual([...new Uint8Array(e.Nf.buffer, 5661224, 30)], expected);
  samples.push({ name, stars: Number(view().getBigInt64(5650800, true)), locked: name === 'locked',
    profileHex: input.toString('hex') });
}
const report = { buildHash: layout.buildHash, wasmSha256: sha(original),
  method: 'Export-section-only instrumentation; original f1568 world, f2545 profile and f2540 locked-shop readers execute C++ writer fixtures. Original code, data, imports and tables unchanged.',
  exportsAdded, unchangedSections, importsInvoked, samples, passed: true };
fs.mkdirSync(path.dirname(output), { recursive: true });
fs.writeFileSync(output, JSON.stringify(report, null, 2) + '\n');
console.log('Original shop world/profile readers: passed');
