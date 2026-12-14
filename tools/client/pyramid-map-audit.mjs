import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const wasmPath = 'reference/52618cae/client.wasm';
const tilesetPath = 'reference/52618cae/embedded/tiles/tileset.tsj';
const source = fs.readFileSync(path.join(root, wasmPath));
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

// Only add exports. The original map generator, RNG, imports, tables, and data
// remain byte-identical to the shipped client.
const harness = Buffer.concat([source.subarray(0, 8), ...sections(source).map(section => {
  if (section.id !== 7) return section.whole;
  const cursor = { value: 0 }, count = readLeb(section.body, cursor);
  const added = Object.entries({ map: 464, kind: 802 }).map(([name, index]) => {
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
const tilesetBytes = fs.readFileSync(path.join(root, tilesetPath));
const tileset = JSON.parse(tilesetBytes);
const tiles = new Map(tileset.tiles.map(tile => [tile.id + 1, tile]));

function collisionSummary(gids) {
  let text = '', count = 0;
  for (const [index, gid] of gids.entries()) {
    if (!gid) continue;
    const tile = tiles.get(gid & 0x1fffffff);
    assert.equal(tile.objectgroup.objects.length, 1);
    const object = tile.objectgroup.objects[0];
    const rectangle = !object.polygon;
    const points = object.polygon ?? [
      { x: 0, y: 0 }, { x: object.width, y: 0 },
      { x: object.width, y: object.height }, { x: 0, y: object.height },
    ];
    const transformed = points.map(point => {
      let x = object.x + point.x, y = object.y + point.y;
      if (gid & 0x20000000) [x, y] = [y, x];
      if (gid & 0x80000000) x = tileset.tilewidth - x;
      if (gid & 0x40000000) y = tileset.tileheight - y;
      return [index % 63 * 512 + x * 2, Math.floor(index / 63) * 512 + y * 2];
    });
    text += `${Number(rectangle)}:${transformed.map(point => point.join(',')).join(';')}\n`;
    count++;
  }
  return { count, sha256: sha256(text) };
}

async function fixture(seed) {
  let e;
  const imports = {}, importCalls = [];
  for (const item of WebAssembly.Module.imports(module)) {
    assert.equal(item.kind, 'function');
    imports[item.module] ??= {};
    imports[item.module][item.name] = (...args) => {
      importCalls.push({ name: item.module + '.' + item.name, args });
      if (item.module === 'a' && item.name === 'Ka') {
        new Uint8Array(e.Nf.buffer).copyWithin(args[0], args[1], args[1] + args[2]);
        return args[0];
      }
      throw new Error('Unexpected original import ' + JSON.stringify(importCalls.at(-1)));
    };
  }
  ({ exports: e } = await WebAssembly.instantiate(module, imports));
  const bytes = () => new Uint8Array(e.Nf.buffer);
  const view = () => new DataView(e.Nf.buffer);
  const u32 = address => view().getUint32(address, true);
  const f32 = address => view().getFloat32(address, true);
  const f64 = address => view().getFloat64(address, true);
  const setU32 = (address, value) => view().setUint32(address, value, true);
  const text = e.Qf(7);
  bytes().set(Buffer.from('pyramid'), text);
  const name = e.Qf(8);
  setU32(name, text);
  setU32(name + 4, 7);
  const request = e.Qf(16);
  bytes().fill(0, request, request + 16);
  const kind = e.probe_kind(name);
  assert.equal(kind, 20);
  view().setUint16(request, kind, true);
  setU32(request + 4, seed);
  e.probe_map(request);
  const wrapper = u32(request + 12), ast = wrapper + 12;
  assert.equal(u32(wrapper + 128), 63);
  assert.equal(u32(wrapper + 132), 63);
  const layerCount = u32(ast + 88), layers = u32(ast + 96);
  assert.equal(layerCount, 2);
  const layer = index => {
    const address = layers + index * 24;
    assert.equal(u32(address), 63);
    assert.equal(u32(address + 4), 63);
    const gids = Array.from({ length: 63 * 63 }, (_, i) => u32(u32(address + 8) + i * 4));
    const encoded = Buffer.alloc(gids.length * 4);
    gids.forEach((value, i) => encoded.writeUInt32LE(value, i * 4));
    return { gids, sha256: sha256(encoded) };
  };
  const floor = layer(0), walls = layer(1);
  const mobCount = u32(wrapper + 388), mobPointers = u32(wrapper + 396);
  const regions = Array.from({ length: mobCount }, (_, i) => {
    const mob = u32(mobPointers + i * 4), choices = u32(mob + 76);
    return {
      difficulty: f32(mob + 60),
      triangles: u32(mob + 4),
      area: f64(mob + 40),
      capacity: f32(mob + 56),
      forceRarity: bytes()[mob + 104],
      maxRarity: bytes()[mob + 105],
      mobs: Array.from({ length: u32(mob + 68) }, (_, j) => ({
        type: bytes()[choices + j * 16], weight: f64(choices + j * 16 + 8),
      })),
    };
  });
  assert.equal(u32(wrapper + 36), 1);
  const drop = u32(wrapper + 44);
  const mapDrop = {
    triangles: u32(drop),
    bounds: [f32(drop + 12), f32(drop + 16), f32(drop + 20), f32(drop + 24)],
    capacity: u32(drop + 28),
    minInterval: f32(drop + 32),
    maxInterval: f32(drop + 36),
    initialTimer: f32(drop + 40),
    area: f64(drop + 48),
    once: Boolean(bytes()[drop + 56]),
    discriminator: bytes()[drop + 59],
  };
  return {
    seed, floorGidsSha256: floor.sha256, wallGidsSha256: walls.sha256,
    collision: collisionSummary(walls.gids), spawnRegions: regions, mapDrop, importCalls,
  };
}

const report = {
  schema: 'world.pyramid-map-audit/1',
  source: { path: wasmPath, sha256: sha256(source), mapFunction: 464, kindFunction: 802 },
  tileset: { path: tilesetPath, sha256: sha256(tilesetBytes) },
  collisionEncoding: 'one line per nonzero wall GID in row order: rectangle(0|1):x,y;x,y;...\\n',
  seeds: await Promise.all([1, 77].map(fixture)),
};
const serialized = JSON.stringify(report, null, 2) + '\n';
const arguments_ = process.argv.slice(2);
if (arguments_.length === 2 && arguments_[0] === '--output') {
  fs.writeFileSync(path.resolve(arguments_[1]), serialized);
} else if (arguments_.length === 2 && arguments_[0] === '--check') {
  assert.equal(fs.readFileSync(path.resolve(arguments_[1]), 'utf8'), serialized);
  console.log('Pyramid original-client evidence matches both seed fixtures');
} else {
  assert.equal(arguments_.length, 0, 'Usage: pyramid-map-audit.mjs [--output|--check path]');
  process.stdout.write(serialized);
}
