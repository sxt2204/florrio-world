// Execute C++ scoreboard fixtures in the original world/component readers.
// Only function exports are added; code, data, imports and tables are unchanged.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { runtimeLayout as layout } from './runtime-layout.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const program = path.resolve(process.argv[2] ?? path.join(root, 'build/world/native/world_hel_scoreboard_test'));
const output = path.resolve(process.argv[3] ?? path.join(root, 'reports/local/hel/scoreboard.json'));
const fixtures = JSON.parse(execFileSync(program, ['--emit-fixtures'], { encoding: 'utf8' }));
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
const exportsAdded = { ctor: 1514, world: 1568, scoreboard: 783, player: 650 };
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
const inert = new Set([4614215, 4614309, 4632807, 4624956, 4625006,
  4626668, 4626717, 4626764, 4626812]);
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
    if (item.module === 'a' && ['a', 'c'].includes(item.name) && inert.has(args[0])) return 0;
    throw Error('Unexpected original import ' + item.module + '.' + item.name + ' ' + JSON.stringify(args));
  };
}
({ exports: e } = await WebAssembly.instantiate(module, imports));
const world = e.Qf(65536);
new Uint8Array(e.Nf.buffer).fill(0, world, world + 65536);
e.probe_ctor(world + 8);
const view = () => new DataView(e.Nf.buffer);
const get = at => view().getUint32(at, true);
function entity(handle) {
  const chunk = get(world + 1512 + ((handle >>> 7) & 252));
  return chunk ? chunk + (handle & 511) * 408 : 0;
}
function enqueue(name) {
  const packet = Buffer.from(fixtures[name], 'hex'), body = packet.subarray(2);
  const queue = e.Qf(12), input = e.Qf(body.length + 1);
  const bytes = new Uint8Array(e.Nf.buffer), data = view();
  bytes.set(body, input); bytes[input + body.length] = 0;
  data.setUint32(queue, input, true); data.setUint32(queue + 4, body.length, true);
  data.setUint32(queue + 8, 0x80000000 | (body.length + 1), true);
  data.setUint32(world + 1840, 1, true); data.setUint32(world + 1844, 1, true);
  data.setUint32(world + 1848, queue, true); data.setUint8(world + 1864, 0);
  e.probe_world(world);
  assert.equal(get(world + 1840), 0, 'Original world reader consumed the fixture');
}
function nativeString(pointer) {
  const data = view(), bytes = new Uint8Array(e.Nf.buffer), long = data.getInt8(pointer + 11) < 0;
  const at = long ? get(pointer) : pointer, length = long ? get(pointer + 4) : bytes[pointer + 11];
  return Buffer.from(bytes.subarray(at, at + length)).toString();
}
const samples = [];
function board(name, expectedRows, alive) {
  // The registry count proves f1568 installed component 18 before the getter.
  assert.equal(get(rootPointer + 812), 1);
  const component = e.probe_scoreboard(entity(32775));
  assert.equal(view().getUint8(component + 176), expectedRows.length);
  assert.equal(get(component + 184), alive);
  const rows = Array.from({ length: 10 }, (_, i) => ({
    id: get(component + 12 + i * 4), score: get(component + 96 + i * 4),
    name: nativeString(component + 188 + i * 12),
  }));
  assert.deepEqual(rows, Array.from({ length: 10 }, (_, i) => expectedRows[i] ?? { id: 0, score: 0, name: '' }));
  samples.push({ name, alive, rows, passed: true });
}
enqueue('initial');
const rootPointer = get(entity(32775));
board('initial', [{ id: 32769, score: 123456789, name: '自己🌸' },
  { id: 32776, score: 0xffffffff, name: 'A long native scoreboard name' }], 12);
const player = e.probe_player(entity(32769));
assert.equal(view().getFloat32(player + 176, true), Math.fround(123456789));
enqueue('updated');
board('updated', [{ id: 32776, score: 0xffffffff, name: 'A long native scoreboard name' }], 1);
assert.equal(view().getFloat32(player + 176, true), 0xffffff00);
enqueue('empty');
board('empty', [], 0);
enqueue('deleted');
assert.equal(get(rootPointer + 812), 0, 'Original deletion removed the scoreboard component');
const report = { buildHash: layout.buildHash, wasmSha256: sha(original),
  method: 'Export-section-only local harness. Unchanged f1568 world reader installs component 18 via f783 and player score via f650 using C++ writer fixtures; verifies all ten slots, Unicode/long names, u32 maximum, f32 fallback boundary, updates, clearing and deletion.',
  limitations: ['HUD drawing was not executed; f2242 consumption and component-presence gating are static evidence.'],
  exportsAdded, unchangedSections, importsInvoked, samples, passed: true };
fs.mkdirSync(path.dirname(output), { recursive: true });
fs.writeFileSync(output, JSON.stringify(report, null, 2) + '\n');
console.log('Original Hel scoreboard/player-score readers: passed');
