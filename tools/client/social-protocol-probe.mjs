// Execute the frozen original chat/ECS readers after changing only exports.
// This is a local Node harness, not a REA provider or a live browser capture.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { runtimeLayout as layout } from './runtime-layout.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
let requestedOutput, writerFixtureProgram;
for (let index = 2; index < process.argv.length; ++index) {
  if (process.argv[index] === '--writer-fixtures') {
    writerFixtureProgram = path.resolve(process.argv[++index]);
  } else {
    assert(!requestedOutput, 'Expected at most one report output path');
    requestedOutput = process.argv[index];
  }
}
const writerFixtures = writerFixtureProgram ? JSON.parse(execFileSync(writerFixtureProgram, ['--emit-fixtures'], { encoding: 'utf8' })) : null;
const cppBytes = name => Buffer.from(writerFixtures[name], 'hex');
const spec = JSON.parse(fs.readFileSync(path.join(root, 'protocol/builds/52618cae.json')));
const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const original = fs.readFileSync(path.join(root, layout.source));
assert.equal(sha(original), layout.wasmSha256);
const exportsAdded = { ctor: 1514, world: 1568, dispatch: 2418, guild: 682, squad: 899, view: 729,
  lookup: 2390, loadLocale: 1245, readArguments: 1538, translate: 383 };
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
  unchangedSections, 'Original code, data, imports and tables remain unchanged');
const module = await WebAssembly.compile(harness);
const importsInvoked = [];
const inertAsmConstants = {
  4614215: 'performance capability', 4614309: 'frozen Date.now',
  4632807: 'storage availability', 4624956: 'storage delete', 4625006: 'storage get',
  4626668: 'userAgent', 4626717: 'referrer', 4626764: 'language', 4626812: 'audio fingerprint',
};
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
      if (item.module === 'a' && ['a', 'c'].includes(item.name) && Object.hasOwn(inertAsmConstants, args[0])) return 0;
      throw new Error('Unexpected original import ' + item.module + '.' + item.name + ' ' + JSON.stringify(args));
    };
  }
  ({ exports: e } = await WebAssembly.instantiate(module, imports));
  const world = e.Qf(65536), scratch = e.Qf(65536);
  new Uint8Array(e.Nf.buffer).fill(0, world, world + 65536);
  e.probe_ctor(world + 8);
  return { e, world, scratch };
}
const byte = value => Buffer.from([value]);
const string = value => Buffer.from(value + '\0');
function fixed(method, value, size) {
  const result = Buffer.alloc(size);
  result[method](value);
  return result;
}
const rawU32 = value => fixed('writeUInt32LE', value, 4);
const u32 = value => rawU32(((value << 17) | (value >>> 15)) >>> 0);
const f32 = value => fixed('writeFloatLE', value, 4);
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
const sparse = (handle, rows, components = []) => Buffer.concat([u32(handle), byte(203), tags(components), indexed(rows)]);
function snapshot(records, tick = 1, deletions = []) {
  const body = Buffer.concat([leb(deletions.length), byte(0), ...deletions.map(u32), byte(0), ...records, rawU32(0)]);
  return Buffer.concat([byte(1), leb(1), leb(tick), leb(0), leb(body.length), body, Buffer.alloc(6)]);
}
const view = state => new DataView(state.e.Nf.buffer);
const get = (state, pointer) => view(state).getUint32(pointer, true);
function pointer(state, handle) {
  const chunk = get(state, state.world + 1512 + ((handle >>> 7) & 252));
  return chunk ? chunk + (handle & 511) * 408 : 0;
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
function nativeString(state, pointer) {
  const data = view(state), bytes = new Uint8Array(state.e.Nf.buffer), long = data.getInt8(pointer + 11) < 0;
  const at = long ? get(state, pointer) : pointer, length = long ? get(state, pointer + 4) : bytes[pointer + 11];
  return Buffer.from(bytes.subarray(at, at + length)).toString();
}
const samples = [];
async function run(name, fn) {
  samples.push({ name, ...await fn(), passed: true });
  console.log(name + ': passed');
}
if (writerFixtures) await run('localized-chat-keys-and-arguments', async () => {
  const translations = {};
  const keys = Object.keys(writerFixtures).filter(key => key.includes('/'));
  for (const locale of ['en_US', 'zh_CN']) {
    // The number formatter caches its grouping on first use. Give each language a fresh client.
    const state = await make(), { e, scratch } = state, data = view(state);
    const memory = Buffer.from(e.Nf.buffer);
    const text = at => memory.toString('utf8', get(state, at), get(state, at) + get(state, at + 4));
    for (const key of keys) {
      e.probe_lookup(scratch, readLeb(cppBytes(key), { value: 0 }));
      assert.equal(text(scratch), key);
    }
    memory.write(locale, scratch + 64);
    data.setUint32(scratch, scratch + 64, true);
    data.setUint32(scratch + 4, locale.length, true);
    e.probe_loadLocale(6485056, scratch);
    data.setUint8(6485068, 1);
    const output = translations[locale] = {};
    for (const name of ['spawn', 'summon', 'defeat', 'damage', 'square', 'forge', 'revive',
      'mark', 'joined', 'guild_created', 'trader', 'gambler', 'prediction']) {
      const input = cppBytes(name), cursor = { value: 0 };
      assert.equal(readLeb(input, cursor), spec.serverCommands.localized_notice);
      const id = readLeb(input, cursor);
      memory.set(input, scratch + 320);
      data.setUint32(scratch, scratch + 320, true);
      data.setUint32(scratch + 4, input.length + 3, true);
      data.setBigUint64(scratch + 8, 0n, true);
      e.probe_dispatch(0, scratch, 1);
      assert.equal(get(state, scratch + 8), input.length);
      assert.equal(get(state, scratch + 12), 0);
      data.setUint32(scratch + 8, cursor.value, true);
      memory.fill(0, scratch + 96, scratch + 112);
      e.probe_readArguments(scratch, scratch + 96);
      assert.equal(get(state, scratch + 8), input.length - 3);
      const args = (BigInt(get(state, scratch + 96)) << 32n) | BigInt(get(state, scratch + 104));
      e.probe_translate(scratch + 120, id, args, 1);
      output[name] = text(scratch + 120);
      assert.ok(output[name].length && !output[name].includes('{'), name);
    }
  }
  assert.match(translations.en_US.spawn, /spawned somewhere/);
  assert.match(translations.en_US.summon, /has been summoned!/);
  assert.match(translations.en_US.defeat, /defeated by A and B!/);
  assert.match(translations.en_US.forge, /has been forged!/);
  assert.match(translations.en_US.damage, /12m damage/);
  assert.match(translations.zh_CN.damage, /1235万点伤害/);
  assert.match(translations.zh_CN.square, /Player合成了.*正方形/);
  assert.equal(translations.zh_CN.mark, 'B标记了你。');
  assert.equal(translations.zh_CN.revive, 'A复活了你。');
  assert.equal(translations.zh_CN.joined, '你加入了小队。');
  assert.equal(translations.en_US.trader, 'I have the coin, if you have wares');
  assert.equal(translations.zh_CN.gambler, '场场飘红！');
  assert.equal(translations.zh_CN.prediction, '吾待此际久矣……');
  return { keysVerified: keys.length, translations };
});
await run('six-chat-channels-and-aligned-boundaries', async () => {
  const state = await make(), data = view(state), inputAt = state.scratch + 32, messages = [];
  for (let channel = 0; channel < 6; ++channel) {
    const message = '你好🌸 channel-' + channel;
    const expected = Buffer.concat([leb(spec.serverCommands.chat), byte(0), leb(channel), leb(0), string(message),
      leb(0), string('Sender中文'), string('a'.repeat(64)), u32(32769), string(message),
      ...(channel % 2 === 0 ? [byte(1), f32(123.25), f32(-456.75), u32(32771), u32(32769)]
        : [byte(0), u32(0), u32(0)]),
      leb(25), string(channel === 3 ? 'Target中文' : '')]);
    const input = writerFixtures ? cppBytes('chat' + channel) : expected;
    assert.deepEqual(input, expected, 'C++ chat writer matches the independently recovered layout');
    new Uint8Array(state.e.Nf.buffer).set(Buffer.concat([input, Buffer.from([127, 127, 127])]), inputAt);
    data.setUint32(state.scratch, inputAt, true); data.setUint32(state.scratch + 4, input.length + 3, true);
    data.setUint32(state.scratch + 8, 0, true); data.setUint32(state.scratch + 12, 0, true);
    state.e.probe_dispatch(0, state.scratch, 1);
    const consumed = get(state, state.scratch + 8), bitOffset = get(state, state.scratch + 12);
    assert.equal(consumed, input.length); assert.equal(bitOffset, 0);
    messages.push({ channel, inputHex: input.toString('hex'), expectedConsumed: input.length, consumed, bitOffset });
  }
  return { messages };
});
await run('player-level-original-component-and-updates', async () => {
  const state = await make(), handle = 32769, levels = [];
  assert.equal(spec.entityFields.player_level.id, 4);
  enqueue(state, snapshot([full(handle)], 1));
  for (const [index, level] of [1, 25, 200].entries()) {
    const expected = sparse(handle, [[4, leb(level)]]);
    const record = writerFixtures ? cppBytes('level' + level) : expected;
    assert.deepEqual(record, expected);
    enqueue(state, snapshot([record], index + 2));
    const component = get(state, pointer(state, handle) + 68);
    assert(component, 'Original reader installed the player component');
    const observed = view(state).getUint16(component + 12, true);
    assert.equal(observed, level);
    levels.push({ sent: level, observed });
  }
  return { component: 2, offset: 12, levels };
});
await run('player-rarity-original-component-and-updates', async () => {
  const state = await make(), handle = 32769, rarities = [];
  assert.equal(spec.entityFields.player_rarity.id, 5);
  enqueue(state, snapshot([full(handle)], 1));
  for (const [index, rarity] of [0, 4, 9, 0].entries()) {
    const expected = sparse(handle, [[5, leb(rarity)]]);
    const record = writerFixtures ? cppBytes('rarity' + rarity) : expected;
    assert.deepEqual(record, expected);
    enqueue(state, snapshot([record], index + 2));
    const component = get(state, pointer(state, handle) + 68);
    assert(component, 'Original reader installed the player component');
    const observed = view(state).getUint8(component + 14);
    assert.equal(observed, rarity);
    rarities.push({ sent: rarity, observed });
  }
  return { component: 2, offset: 14, rarities };
});
await run('guild-flower-references-clear-delete-and-relink', async () => {
  const state = await make(), handle = 32769;
  assert.equal(spec.entityFields.guild_member_flowers.id, 79);
  enqueue(state, snapshot([full(32771), full(32772)], 1));
  const record = sparse(handle, [[79, indexed([[1, u32(32771)], [100, u32(32772)]])]], [22]);
  enqueue(state, snapshot([record], 2));
  const guild = state.e.probe_guild(pointer(state, handle));
  const read = index => {
    const entity = get(state, guild + 3568 + index * 12);
    return entity ? get(state, entity + 28) : 0;
  };
  assert.deepEqual([read(0), read(99)], [32771, 32772]);
  enqueue(state, snapshot([sparse(handle, [[79, indexed([[1, u32(0)]])]])], 3));
  assert.deepEqual([read(0), read(99)], [0, 32772], 'Clearing one reference preserves other slots');
  enqueue(state, snapshot([], 4, [32772]));
  assert.equal(read(99), 0, 'Deleting the flower clears its native intrusive guild reference');
  const replacement = 32772 + 32768;
  enqueue(state, snapshot([full(replacement),
    sparse(handle, [[79, indexed([[100, u32(replacement)]])]])], 5));
  assert.equal(read(99), replacement, 'The guild reference can follow a new flower generation');
  const rootPointer = get(state, pointer(state, handle));
  enqueue(state, snapshot([], 6, [handle]));
  assert.equal(get(state, rootPointer + 1028), 0);
  return { component: 22, offset: 3568, stride: 12, firstLast: [32771, 32772],
    replacement, collectionCountAfterDelete: 0 };
});
await run('guild-and-squad-first-last-slots-and-clear', async () => {
  const state = await make();
  const configurations = [
    { name: 'guild', component: 22, capacity: 100, fields: [72, 73, 75, 77, 81],
      offsets: [32, 1632, 2444, 2956, 5180], scalarFields: [[74, 2432], [76, 2944], [78, 3556], [80, 5168], [82, 6780]] },
    { name: 'squad', component: 23, capacity: 4, fields: [85, 83, 87, 84, 86],
      offsets: [76, 12, 204, 44, 140], scalarFields: [] },
  ];
  const results = [];
  let tick = 2;
  for (const cfg of configurations) {
    const handle = cfg.name === 'guild' ? 32769 : 32770;
    enqueue(state, snapshot([full(handle)], tick++));
    const codecs = [string, u32, byte, cfg.name === 'guild' ? leb : u32, string];
    const values = [['First-中文', 'Last🌸'], [32769, 32770], [1, 3], [25, 150], ['first-account', 'last-account']];
    const rows = cfg.fields.map((field, i) => [field, indexed([[1, codecs[i](values[i][0])], [cfg.capacity, codecs[i](values[i][1])]])]);
    rows.push(...cfg.scalarFields.map(([id]) => [id, string('scalar-' + id + '-中文')]));
    rows.sort((a, b) => a[0] - b[0]);
    const packet = snapshot([sparse(handle, rows, [cfg.component])], tick++);
    enqueue(state, packet);
    const component = state.e['probe_' + cfg.name](pointer(state, handle));
    const strides = [12, 4, 1, cfg.name === 'guild' ? 2 : 4, 12];
    const readers = [nativeString, get, (s, p) => view(s).getUint8(p),
      cfg.name === 'guild' ? (s, p) => view(s).getUint16(p, true) : get, nativeString];
    const readSlots = () => cfg.offsets.map((offset, i) => [0, cfg.capacity - 1].map(index => readers[i](state, component + offset + index * strides[i])));
    assert.deepEqual(readSlots(), values);
    const scalars = cfg.scalarFields.map(([id, offset]) => nativeString(state, component + offset));
    assert.deepEqual(scalars, cfg.scalarFields.map(([id]) => 'scalar-' + id + '-中文'));
    const rootPointer = get(state, pointer(state, handle));
    const countOffset = cfg.name === 'guild' ? 1028 : 1096;
    assert.equal(get(state, rootPointer + countOffset), 1);
    assert.equal(get(state, get(state, rootPointer + countOffset + 8)), component);
    const clearRows = cfg.fields.map((field, i) => [field, indexed(Array.from({ length: cfg.capacity }, (_, index) =>
      [index + 1, codecs[i](i === 0 || i === 4 ? '' : 0)]))]);
    clearRows.push(...cfg.scalarFields.map(([id]) => [id, string('')]));
    clearRows.sort((a, b) => a[0] - b[0]);
    const clearPacket = snapshot([sparse(handle, clearRows)], tick++);
    enqueue(state, clearPacket);
    for (let i = 0; i < cfg.fields.length; ++i) {
      for (let index = 0; index < cfg.capacity; ++index) {
        assert.equal(readers[i](state, component + cfg.offsets[i] + index * strides[i]), i === 0 || i === 4 ? '' : 0);
      }
    }
    const deletePacket = snapshot([], tick++, [handle]);
    enqueue(state, deletePacket);
    assert.equal(get(state, rootPointer + countOffset), 0, 'Deleting the dedicated entity removes native membership');
    results.push({ name: cfg.name, component: cfg.component, capacity: cfg.capacity,
      packetHex: packet.toString('hex'), clearPacketHex: clearPacket.toString('hex'),
      deletePacketHex: deletePacket.toString('hex'), values, scalars, collectionCountAfterDelete: 0 });
  }
  return { results };
});
await run('view-component-social-invitations-and-clear', async () => {
  const state = await make(), handle = 32769;
  enqueue(state, snapshot([full(handle)]));
  const packet = snapshot([sparse(handle, [[46, Buffer.concat([byte(1), string('Squad邀请人🌸')])],
    [49, Buffer.concat([byte(1), string('GuildFirst中文'), string('GuildSecond🌸')])]], [13])], 2);
  enqueue(state, packet);
  const component = state.e.probe_view(pointer(state, handle));
  const read = () => ({ squadPresent: view(state).getUint8(component + 52),
    squadInviter: nativeString(state, component + 40), guildPresent: view(state).getUint8(component + 128),
    guildFirst: nativeString(state, component + 104), guildSecond: nativeString(state, component + 116) });
  const values = read();
  assert.deepEqual(values, { squadPresent: 1, squadInviter: 'Squad邀请人🌸', guildPresent: 1,
    guildFirst: 'GuildFirst中文', guildSecond: 'GuildSecond🌸' });
  const clearPacket = snapshot([sparse(handle, [[46, byte(0)], [49, byte(0)]])], 3);
  enqueue(state, clearPacket);
  assert.equal(read().squadPresent, 0); assert.equal(read().guildPresent, 0);
  return { packetHex: packet.toString('hex'), clearPacketHex: clearPacket.toString('hex'), values,
    clearedPresence: [read().squadPresent, read().guildPresent] };
});
if (writerFixtures) await run('cpp-writers-original-native-destinations', async () => {
  const state = await make();
  // Private social entities are created from sparse records directly. They do
  // not need geometry, style, or an existing visible world body.
  enqueue(state, snapshot([full(32771), full(32772)]));
  const packet = snapshot([cppBytes('guild'), cppBytes('squad'), cppBytes('invites')], 2);
  enqueue(state, packet);
  for (const handle of [32769, 32770, 32773]) assert.equal(get(state, pointer(state, handle) + 28), handle);
  const guild = state.e.probe_guild(pointer(state, 32769)), squad = state.e.probe_squad(pointer(state, 32770));
  const invitation = state.e.probe_view(pointer(state, 32773));
  const firstLast = (at, stride, count, read) => [0, count - 1].map(index => read(state, at + index * stride));
  const guildValues = {
    name: nativeString(state, guild + 2432), tag: nativeString(state, guild + 5168), motd: nativeString(state, guild + 2944),
    leader: nativeString(state, guild + 3556),
    names: firstLast(guild + 32, 12, 100, nativeString), accounts: firstLast(guild + 5180, 12, 100, nativeString),
    ids: firstLast(guild + 1632, 4, 100, get), flags: firstLast(guild + 2444, 1, 100, (s, p) => view(s).getUint8(p)),
    maps: firstLast(guild + 2956, 2, 100, (s, p) => view(s).getUint16(p, true)),
    flowers: firstLast(guild + 3568, 12, 100, (s, p) => {
      const entity = get(s, p);
      return entity ? get(s, entity + 28) : 0;
    }),
  };
  assert.deepEqual(guildValues, { name: 'Native Guild', tag: 'NT', motd: '你好<n/>World', leader: 'first-account', names: ['First-中文', 'Last🌸'],
    accounts: ['first-account', 'last-account'], ids: [12345, 54321], flags: [39, 37], maps: [1, 2],
    flowers: [32771, 32772] });
  const squadValues = {
    flowers: firstLast(squad + 12, 4, 4, get), ids: firstLast(squad + 44, 4, 4, get),
    names: firstLast(squad + 76, 12, 4, nativeString), guildTags: firstLast(squad + 140, 12, 4, nativeString),
    flags: firstLast(squad + 204, 1, 4, (s, p) => view(s).getUint8(p)),
  };
  assert.deepEqual(squadValues, { flowers: [32771, 32772], ids: [12345, 54321], names: ['First-中文', 'Last🌸'],
    guildTags: ['FT', 'LT'], flags: [3, 1] });
  assert.equal(nativeString(state, invitation + 40), 'Squad邀请人🌸');
  assert.equal(nativeString(state, invitation + 104), 'GuildFirst中文');
  assert.equal(nativeString(state, invitation + 116), 'GuildSecond🌸');
  assert.equal(view(state).getUint8(invitation + 52), 1); assert.equal(view(state).getUint8(invitation + 128), 1);
  const clearPacket = snapshot([cppBytes('invites_empty'), cppBytes('guild_flowers_empty')], 3);
  enqueue(state, clearPacket);
  assert.equal(view(state).getUint8(invitation + 52), 0); assert.equal(view(state).getUint8(invitation + 128), 0);
  assert.equal(get(state, guild + 3568), 0);
  assert.equal(get(state, guild + 3568 + 99 * 12), 0);
  return { writerSource: 'tests/native/social_wire_test.cpp', writerSourceSha256: sha(fs.readFileSync(path.join(root, 'tests/native/social_wire_test.cpp'))),
    packetHex: packet.toString('hex'), clearPacketHex: clearPacket.toString('hex'), guildValues, squadValues };
});
const report = { schemaVersion: 1, buildHash: spec.buildHash, wasmSha256: sha(original),
  method: 'Original Wasm functions with export-only instrumentation; native constructor/ECS reader run, chat runs skip-effects=1. No main, browser, live socket or UI state. Host imports use allowlisted inert selectors and original memcpy semantics.',
  exportsAdded, unchangedSections, inertAsmConstants, importsInvoked, samples,
  cppWriterFixturesUsed: !!writerFixtures,
  limitations: ['Chat probe establishes payload boundaries, not channel routing or UI rendering.',
    'Array capacity is corroborated by constructor initialization and first/last-slot execution.',
    'Guild flower references are executed and checked in native memory; marker rendering requires the separate browser test.'],
  passed: samples.every(sample => sample.passed) };
const output = requestedOutput ? path.resolve(requestedOutput) : path.join(root, 'docs/protocol/social-runtime-52618cae.json');
fs.mkdirSync(path.dirname(output), { recursive: true });
fs.writeFileSync(output, JSON.stringify(report, null, 2) + '\n');
console.log(path.relative(root, output));
