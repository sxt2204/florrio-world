// Exercise the frozen original NPC readers by adding exports only.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import assert from 'node:assert/strict';
import { runtimeLayout as layout } from './runtime-layout.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
let requestedOutput, writerFixtureProgram;
for (let i = 2; i < process.argv.length; ++i) {
  if (process.argv[i] === '--writer-fixtures') writerFixtureProgram = path.resolve(process.argv[++i]);
  else {
    assert(!requestedOutput, 'Expected at most one report path');
    requestedOutput = process.argv[i];
  }
}
const fixtures = writerFixtureProgram
  ? JSON.parse(execFileSync(writerFixtureProgram, ['--emit-fixtures'], { encoding: 'utf8' })) : null;
const fixture = (name, expected) => {
  if (!fixtures) return expected;
  const bytes = Buffer.from(fixtures[name], 'hex');
  assert.deepEqual(bytes, expected, 'C++ writer agrees with recovered layout: ' + name);
  return bytes;
};
const spec = JSON.parse(fs.readFileSync(path.join(root, 'protocol/builds/52618cae.json')));
const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const original = fs.readFileSync(path.join(root, layout.source));
assert.equal(sha(original), layout.wasmSha256);
const exportsAdded = { ctor: 1514, world: 1568, dispatch: 2418, recipes: 761, profile: 2545,
  mobDefinition: 484, petalInit: 429 };
function leb(value) {
  let rest = BigInt(value);
  const bytes = [];
  do {
    const byte = Number(rest & 127n);
    rest >>= 7n;
    bytes.push(byte | (rest ? 128 : 0));
  } while (rest);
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
const importsInvoked = [];
const inertAsmConstants = new Set([4614215, 4614309, 4632807, 4624956, 4625006,
  4626668, 4626717, 4626764, 4626812, 4632879, 4633018]);
async function make() {
  let e;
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
        // Original getentropy import; keep constructor randomness reproducible.
        new DataView(e.Nf.buffer).setUint32(args[0], 1337, true);
        return 0;
      }
      if (item.module === 'a' && item.name === 'a' && args[0] === 4632952) {
        const language = Buffer.from('en-US\0'), at = e.Qf(language.length);
        new Uint8Array(e.Nf.buffer).set(language, at);
        return at;
      }
      if (item.module === 'a' && ['a', 'c'].includes(item.name) && inertAsmConstants.has(args[0])) return 0;
      throw Error('Unexpected original import ' + item.module + '.' + item.name + ' ' + JSON.stringify(args));
    };
  }
  ({ exports: e } = await WebAssembly.instantiate(module, imports));
  const world = e.Qf(65536), scratch = e.Qf(65536), renderer = e.Qf(65536);
  const state = { e, world, scratch, renderer };
  new Uint8Array(e.Nf.buffer).fill(0, world, world + 65536);
  new Uint8Array(e.Nf.buffer).fill(0, renderer, renderer + 65536);
  e.probe_ctor(world + 8);
  view(state).setUint32(world + 1396, renderer, true);
  return state;
}
const byte = value => Buffer.from([value]);
function fixed(method, value, size) {
  const result = Buffer.alloc(size);
  result[method](value);
  return result;
}
const rawU32 = value => fixed('writeUInt32LE', value, 4);
const u32 = value => rawU32(((value << 17) | (value >>> 15)) >>> 0);
const u16 = value => fixed('writeUInt16LE', value, 2);
const f32 = value => fixed('writeFloatLE', value, 4);
const string = value => Buffer.concat([Buffer.from(value), byte(0)]);
function indexed(rows) {
  let previous = 0;
  return Buffer.concat([...rows.flatMap(([id, value]) => {
    const tag = leb((id - previous) ^ 1);
    previous = id;
    return [tag, value];
  }), leb(1)]);
}
const tags = ids => indexed(ids.map(id => [id, Buffer.alloc(0)]));
const full = handle => Buffer.concat([u32(handle), byte(203 ^ 1 ^ 128), tags([4, 7]),
  byte(3), f32(25.5), f32(-456.75), f32(123.25), u32(0), Buffer.alloc(2)]);
const sparse = (handle, rows, components = []) =>
  Buffer.concat([u32(handle), byte(203), tags(components), indexed(rows)]);
function snapshot(records, tick = 1) {
  const body = Buffer.concat([leb(0), byte(0), byte(0), ...records, rawU32(0)]);
  return Buffer.concat([byte(1), leb(1), leb(tick), leb(0), leb(body.length), body, Buffer.alloc(6)]);
}
const view = state => new DataView(state.e.Nf.buffer);
const get = (state, pointer) => view(state).getUint32(pointer, true);
function pointer(state, handle) {
  return get(state, state.world + 1512 + ((handle >>> 7) & 252)) + (handle & 511) * 408;
}
function enqueue(state, packet) {
  const body = packet.subarray(2), q = state.e.Qf(12), input = state.e.Qf(body.length + 1);
  const bytes = new Uint8Array(state.e.Nf.buffer), data = view(state);
  bytes.set(body, input); bytes[input + body.length] = 0;
  data.setUint32(q, input, true); data.setUint32(q + 4, body.length, true);
  data.setUint32(q + 8, 0x80000000 | (body.length + 1), true);
  data.setUint32(state.world + 1840, 1, true); data.setUint32(state.world + 1844, 1, true);
  data.setUint32(state.world + 1848, q, true); data.setUint8(state.world + 1864, 0);
  state.e.probe_world(state.world);
  assert.equal(get(state, state.world + 1840), 0, 'Original world queue consumed');
}
function reader(state, input) {
  const inputAt = state.scratch + 32, data = view(state);
  new Uint8Array(state.e.Nf.buffer).set(Buffer.concat([input, Buffer.from([127, 127, 127])]), inputAt);
  data.setUint32(state.scratch, inputAt, true); data.setUint32(state.scratch + 4, input.length + 3, true);
  data.setUint32(state.scratch + 8, 0, true); data.setUint32(state.scratch + 12, 0, true);
}
const samples = [];
async function run(name, fn) {
  samples.push({ name, ...await fn(), passed: true });
  console.log(name + ': passed');
}
await run('original-assembler-recipe-order', async () => {
  const state = await make();
  state.e.probe_recipes(state.scratch);
  const base = get(state, state.scratch), count = get(state, state.scratch + 4), recipes = [];
  assert.equal(count, 20);
  for (let id = 0; id < count; ++id) {
    const at = base + id * 88;
    const values = offset => Array.from({ length: view(state).getUint8(at + offset) }, (_, i) => ({
      type: view(state).getUint8(at + offset + 4 + i * 8),
      count: get(state, at + offset + 8 + i * 8),
    }));
    recipes.push({ id, inputs: values(0), outputs: values(44) });
  }
  return { base, stride: 88, recipes };
});
await run('npc-native-render-factories', async () => {
  const state = await make(), definitions = [];
  for (const [type, vtable, factoryTableSlot, factoryFunction, drawFunction] of [
    [62, 4435164, 285, 7767, 7493], [64, 4435304, 287, 7764, 7497],
    [66, 4435368, 289, 7763, 7502], [75, 4435624, 298, 7759, 7608],
    [84, 4436020, 307, 7752, 7747]]) {
    const definition = state.e.probe_mobDefinition(type);
    assert.equal(get(state, definition + 144), factoryTableSlot);
    definitions.push({ type, definition, factoryTableSlot, factoryFunction, drawFunction,
      vtable, methods: Array.from({ length: 10 }, (_, i) => get(state, vtable + i * 4)) });
  }
  return { definitions };
});
await run('unique-petal-native-resolved-scalars', async () => {
  const state = await make(), values = [];
  state.e.probe_petalInit();
  for (const type of [3, 13, 22, 26, 33, 37, 38, 71, 77, 79, 94, 95, 96, 99, 100, 101, 109]) {
    const slot = get(state, 5716288 + type * 40), rarities = [];
    for (const rarity of [7, 8, 9]) {
      const bytes = new Uint8Array(state.e.Nf.buffer);
      bytes.fill(0, state.scratch, state.scratch + 32);
      bytes[state.scratch] = type; bytes[state.scratch + 1] = rarity;
      const object = state.e.yg.get(slot)(state.scratch), vtable = get(state, object);
      const methods = [20, 48, 56, 60, 72].map(offset => {
        const methodSlot = get(state, vtable + offset);
        return { offset, slot: methodSlot, value: state.e.yg.get(methodSlot)(object) };
      });
      rarities.push({ rarity, vtable, methods });
      state.e.yg.get(get(state, vtable + 4))(object);
    }
    values.push({ type, factoryTableSlot: slot, rarities });
  }
  for (const row of values) {
    const eternal = row.rarities[1], unique = row.rarities[2];
    assert(unique.methods.every(method => Number.isFinite(method.value)));
    assert(unique.methods[0].value >= 1, 'Native Unique has at least one copy');
    if (row.type === 94) {
      assert.notEqual(unique.vtable, eternal.vtable, 'Fragment has a distinct Unique factory branch');
      assert.deepEqual(unique.methods.map(method => method.value), [1, 0, 8000, 0, 0]);
    } else {
      assert.equal(unique.vtable, eternal.vtable);
      assert.deepEqual(unique.methods, eternal.methods, 'Sparse Unique scalar inheritance: ' + row.type);
    }
  }
  const exportedAt = state.e.dg();
  const exportedBytes = new Uint8Array(state.e.Nf.buffer);
  const exportedEnd = exportedBytes.indexOf(0, exportedAt);
  const exportText = Buffer.from(exportedBytes.subarray(exportedAt, exportedEnd)).toString();
  const exported = exportText.trim().split('\n').map(line => JSON.parse(line));
  const archivedText = fs.readFileSync(path.join(root, 'reference/52618cae/exports/petals.jsonl'), 'utf8');
  assert.deepEqual(exported, archivedText.trim().split('\n').map(line => JSON.parse(line)),
    'Executing the original petal exporter reproduces the archived sparse rarity rows');
  const exportedUniqueRows = values.map(({ type }) => {
    const petal = exported.find(row => row.id === type);
    assert(petal);
    if (![94, 100].includes(type)) assert.deepEqual(petal.rarities[9], {}, 'Native inherited Unique row: ' + type);
    return { type, row: petal.rarities[9] };
  });
  return { values, methodOffsets: { copies: 20, opaqueFlag: 48, reload: 56, activation: 60,
    spawnMana: 72 }, exportedUniqueRows, originalExporterFunction: 7000,
    originalExportSha256: sha(Buffer.from(exportText)),
    archivedExportSha256: sha(Buffer.from(archivedText)) };
});
await run('npc-effect-flags-assembler-offer-and-clear', async () => {
  const state = await make(), handle = 32769;
  enqueue(state, snapshot([full(handle)]));
  const flags = 1 | 8 | 32 | 64 | 128 | 256 | 512;
  const expected = sparse(handle, [[53, u16(flags)], [54, Buffer.from([1, 19, 9])]]);
  const record = fixture('interaction', expected);
  enqueue(state, snapshot([record], 2));
  const effects = get(state, pointer(state, handle) + 96);
  assert(effects);
  assert.equal(view(state).getUint16(effects + 12, true), flags);
  assert.deepEqual([...new Uint8Array(state.e.Nf.buffer, effects + 14, 3)], [19, 9, 1]);
  const clear = fixture('interaction_empty', sparse(handle, [[53, u16(9)], [54, byte(0)]]));
  enqueue(state, snapshot([clear], 3));
  assert.equal(view(state).getUint16(effects + 12, true), 9);
  assert.equal(view(state).getUint8(effects + 16), 0);
  return { effectsOffset: 96, flagsOffset: 12, offerOffsets: [14, 15, 16],
    recordHex: record.toString('hex'), clearHex: clear.toString('hex'), flags, clearFlags: 9 };
});
await run('unique-cooldowns-native-world-component', async () => {
  const state = await make(), handle = 32770, last = 1800000001n;
  const expected = sparse(handle, [[117, indexed([[1, leb(1800000000)], [119, leb(last)]])]]);
  const record = fixture('cooldowns', expected);
  enqueue(state, snapshot([record]));
  const data = view(state), base = state.renderer + 23360;
  assert.equal(data.getBigUint64(base, true), 1800000000n);
  assert.equal(data.getBigUint64(base + 118 * 8, true), last);
  const clear = fixture('cooldowns_clear', sparse(handle, [[117, indexed([[1, leb(0)]])]]));
  enqueue(state, snapshot([clear], 2));
  assert.equal(view(state).getBigUint64(base, true), 0n);
  assert.equal(view(state).getBigUint64(base + 118 * 8, true), last);
  return { component: 29, rendererOffset: 23360, firstLastTypes: [0, 118],
    firstLastExpiry: ['1800000000', String(last)], recordHex: record.toString('hex') };
});
await run('npc-result-readers-and-command-boundaries', async () => {
  const state = await make(), results = [];
  const cases = [
    ['oracle_true', Buffer.from([23, 1]), 1],
    ['trade_false', Buffer.from([25, 0]), 1],
    ['forge_true', Buffer.from([74, 1]), 1],
    ['assemble', Buffer.concat([byte(34), byte(1), byte(19), leb(9), leb(150)]), 0],
    ['absorb', Buffer.concat([byte(98), leb(150), leb(118), byte(7), byte(1)]), 1],
  ];
  for (const [name, expected, expectedBit] of cases) {
    const input = fixture(name, expected);
    reader(state, input);
    state.e.probe_dispatch(0, state.scratch, 1);
    const consumed = get(state, state.scratch + 8), bit = get(state, state.scratch + 12);
    assert.equal(consumed, input.length - (expectedBit ? 1 : 0), name);
    assert.equal(bit, expectedBit, name);
    results.push({ name, inputHex: input.toString('hex'), consumed, bit });
  }
  reader(state, Buffer.concat(cases.map(([name, expected]) => fixture(name, expected))));
  const successiveEnds = [];
  for (let i = 0; i < cases.length; ++i) {
    state.e.probe_dispatch(0, state.scratch, 1);
    const end = results.slice(0, i + 1).reduce((sum, item) => sum + item.inputHex.length / 2, 0);
    assert.equal(get(state, state.scratch + 8), end - (cases[i][2] ? 1 : 0));
    assert.equal(get(state, state.scratch + 12), cases[i][2]);
    successiveEnds.push(end);
  }
  return { results, skipEffects: true, successiveEnds };
});
await run('npc-native-green-chat-sender-variant', async () => {
  const state = await make(), message = 'Today is a great day for trade.';
  const input = fixture('npc_chat', Buffer.concat([
    leb(spec.serverCommands.chat), byte(0), leb(0), leb(0), string(message),
    leb(1), leb(62), byte(0), string(''), u32(0), string(message),
    byte(1), f32(123.25), f32(-456.75), u32(32770), u32(32769), leb(0), string(''),
  ]));
  reader(state, input);
  state.e.probe_dispatch(0, state.scratch, 1);
  assert.equal(get(state, state.scratch + 8), input.length);
  assert.equal(get(state, state.scratch + 12), 0);
  return { inputHex: input.toString('hex'), consumed: input.length, senderVariant: 1,
    senderDescriptor: { type: 62, rarity: 0 }, color: [126, 239, 109],
    colorEvidence: 'Original f2418 instructions35523..35530 and37302..37309.',
    bubble: { attachedEntity: 32769, region: 32770, position: [123.25, -456.75] } };
});
await run('npc-native-result-ui-state', async () => {
  const state = await make(), data = view(state);
  const cases = [
    { name: 'oracle_true', bytes: Buffer.from([23, 1]), initialized: 4643688,
      busy: 4643680, outcome: 4643632 },
    { name: 'trade_false', bytes: Buffer.from([25, 0]), initialized: 5221880,
      busy: 5221872, outcome: 5221826 },
  ];
  for (const test of cases) {
    data.setUint8(test.initialized, 1);
    data.setUint8(test.busy, 1);
    data.setUint8(test.outcome + 1, 1);
    reader(state, fixture(test.name, test.bytes));
    state.e.probe_dispatch(0, state.scratch, 0);
    assert.equal(data.getUint8(test.busy), 0);
    assert.equal(data.getUint8(test.outcome), test.name === 'oracle_true' ? 1 : 0);
    assert.equal(data.getUint8(test.outcome + 1), test.name === 'oracle_true' ? 1 : 0);
  }
  data.setUint8(5704632, 1); data.setUint8(5704624, 1);
  data.setFloat64(5704608, -6000, true);
  reader(state, fixture('forge_true', Buffer.from([74, 1])));
  state.e.probe_dispatch(0, state.scratch, 0);
  assert.equal(data.getUint8(5704624), 0);
  assert.equal(data.getUint8(5704568), 1);
  assert.equal(data.getUint8(5704569), 1);
  data.setUint8(5338704, 1); data.setUint8(5338696, 1);
  reader(state, fixture('assemble', Buffer.from([34, 1, 19, 9, 150, 1])));
  state.e.probe_dispatch(0, state.scratch, 0);
  assert.equal(data.getUint8(5338696), 0);
  assert.deepEqual([...new Uint8Array(state.e.Nf.buffer, 5338640, 3)], [1, 19, 9]);
  assert.equal(data.getUint32(5338644, true), 150);
  return { traderBusy: 0, traderSuccess: false, oracleBusy: 0, oracleSuccess: true,
    forgeBusy: 0, forgeSuccess: true, assemblerBusy: 0,
    assemblerResult: { recipe: 19, rarity: 9, count: 150 },
    clock: 'Allowlisted frozen Date.now import returns zero; forge start is -6000ms.' };
});
if (fixtures) await run('npc-profile-native-account-state', async () => {
  const state = await make(), packet = Buffer.from(fixtures.profile, 'hex'), cursor = { value: 0 };
  assert.equal(readLeb(packet, cursor), spec.serverCommands.profile);
  const length = readLeb(packet, cursor), input = packet.subarray(cursor.value, cursor.value + length);
  assert.equal(input.length, length);
  reader(state, input);
  state.e.probe_profile(state.scratch);
  assert.equal(get(state, state.scratch + 8), input.length);
  const data = view(state);
  assert.equal(data.getFloat64(5662320, true), 1800000200.25);
  assert.equal(data.getBigInt64(5662328, true), 50000000n);
  assert.equal(data.getUint8(5662336), 1);
  const timestamps = [];
  for (let at = 5655584; at < 5662336; ++at) {
    const value = data.getFloat64(at, true);
    if (value === 1800000000.25 || value === 1800000100.25) timestamps.push({ address: at, value });
  }
  assert.equal(timestamps.length, 2);
  const clearPacket = Buffer.from(fixtures.profile_empty, 'hex'), clearCursor = { value: 0 };
  assert.equal(readLeb(clearPacket, clearCursor), spec.serverCommands.profile);
  const clearLength = readLeb(clearPacket, clearCursor);
  reader(state, clearPacket.subarray(clearCursor.value, clearCursor.value + clearLength));
  state.e.probe_profile(state.scratch);
  assert.equal(get(state, state.scratch + 8), clearLength);
  assert.equal(view(state).getUint8(5661184), 0);
  assert.equal(view(state).getUint8(5661208), 0);
  assert.equal(view(state).getUint8(5662336), 0);
  return { timestamps, crystal: { timestampAddress: 5662320, timestamp: 1800000200.25,
    debtAddress: 5662328, debt: '50000000', presenceAddress: 5662336 }, clearedPresence: [0, 0, 0] };
});
const report = { schemaVersion: 1, buildHash: spec.buildHash, wasmSha256: sha(original),
  method: 'Original Wasm with export-section-only instrumentation. Native ECS, recipe initialization and reliable readers execute locally. No browser, live service, or main loop is run.',
  exportsAdded, unchangedSections, importsInvoked, samples, cppWriterFixturesUsed: !!fixtures,
  limitations: ['skip-effects=1 verifies result payload parsing but does not execute UI animations.',
    'NPC panels are selected by original followed-player effect flags; rendering is validated separately.'],
  passed: samples.every(sample => sample.passed) };
const output = requestedOutput ? path.resolve(requestedOutput)
  : path.join(root, 'docs/protocol/npc-runtime-52618cae.json');
fs.mkdirSync(path.dirname(output), { recursive: true });
fs.writeFileSync(output, JSON.stringify(report, null, 2) + '\n');
console.log(path.relative(root, output));
