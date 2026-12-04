import { buildHash } from './protocol.mjs';

// Read-only diagnostic layout for build 367f7f58cf1d58cdab9c5375804f83d84adb471f.
// Field stores: original f1434/f1968; getters: f653/f735/f840/f971/f1065-f1067,
// f1217-f1221/f1428/f1430; rendering: f636/f879/f1450/f1971/f2380/f2385.
// Evidence: reference/2026-12-04/evidence/client-update/observer-runtime-layout.json.
export const codecLayout = Object.freeze({
  tableExport: 'xg', clientCodecSlot: 1524, serverCodecSlot: 1525,
});

export const runtimeLayout = Object.freeze({
  buildHash,
  source: 'reference/2026-12-04/client.wasm',
  wasmSha256: '0eac9565f03db5cb53bd4efb5eeef9625d5ce96ea39e13d19e122f1ab4d31d10',
  importFunctionCount: 362,
  exports: Object.freeze({ memory: 'Nf', constructors: 'Of', allocate: 'Qf', release: 'Pf' }),
  functions: Object.freeze({
    round: 377, pow: 483, updateExperience: 1713, bodyDamage: 1300, statistics: 4945,
  }),
  globals: Object.freeze({
    world: 5595152, active: 5595144, connectingAlpha: 5091896,
    rechargeWidgetCount: 5170420, rechargeWidgets: 5170428,
    inventory: 5149328, nativeWebPathReady: 5363468,
    transition: 5091328, iris: 5599384,
    totalExperience: 5149312, displayedLevel: 5160892, experienceRemainder: 5160896,
    talents: 5154088, visitedMaps: 5159668,
    connected: 5161048, profileInitialized: 5161056, profileRequested: 5161057,
    profileReady: 5161058, hasPasskey: 5160867, passkeySkipped: 5086153,
    restricted: 5159800, restrictedUntil: 5159792,
    settingsInitialized: 5607900, autoSave: 5607882, selectedLoadout: 4543180,
    loadouts: 5606936, talentTreeX: 5529768, talentTreeY: 5529772, talentTreePan: 5292108,
  }),
  world: Object.freeze({
    entityChunks: 1512, viewCount: 696, views: 704, regionCount: 764, regions: 772,
    rechargeCount: 72, recharge: 80, rendererOwner: 1396, clockPresent: 13,
    maxTick: 1352, latestTick: 1356, requestAck: 1436,
  }),
  ecs: Object.freeze({ webCount: 644, webs: 652, portalCount: 1108, portals: 1116 }),
  entity: Object.freeze({
    bytes: 408, chunkCount: 64, chunkSize: 512, indexMask: 32767, chunkShift: 9,
    handle: 28, player: 76, radius: 64, transform: 84, petal: 68, health: 72,
    style: 80, projectile: 88, effects: 92, mob: 96, drop: 108,
    linkedFlags: 58, linkedMask: 4, petalOwner: 136, transformFollow: 148,
  }),
  transform: Object.freeze({
    parent: 16, x: 12, y: 28, angle: 32,
    worldValid: 352, worldX: 360, worldY: 368, worldAngle: 376,
  }),
  player: Object.freeze({
    flags: 16, gaze: 12, equipment: 60, equipmentSlots: 20, descriptorBytes: 2, talents: 185,
    mouth: 296, expression: 300, rotation: 308, spin: 312,
    poison: 316, dandelion: 320, otherTint: 324,
  }),
  health: Object.freeze({ amount: 12, shield: 13, flags: 14 }),
  radius: Object.freeze({ value: 16 }),
  effects: Object.freeze({ flags: 12 }),
  style: Object.freeze({ flags: 13, layer: 12, visible: 24 }),
  petal: Object.freeze({ type: 12, rarity: 13, renderer: 24 }),
  projectile: Object.freeze({
    flags: 12, type: 13, renderer: 24,
    // Original f1450 installs these tables for native projectile types 1, 2, 5.
    vtables: Object.freeze({ dandelion: 4489568, hornet: 4456012, bumble: 4489588 }),
  }),
  mob: Object.freeze({ type: 12, rarity: 13, renderer: 32 }),
  wormRenderer: Object.freeze({ mouth: 24, trailPoints: 40, fade: 124 }),
  drop: Object.freeze({ type: 12, rarity: 13, variant: 14, collected: 15, count: 16, renderer: 32 }),
  web: Object.freeze({ flags: 12, opacity: 20 }),
  portal: Object.freeze({ rgb: 12, colorBytes: 3, phase: 24 }),
  region: Object.freeze({ type: 16, asset: 24, initialized: 60 }),
  view: Object.freeze({ flags: 72, followedEntity: 132, cameraX: 48, cameraY: 144, zoom: 40 }),
  recharge: Object.freeze({ index: 21, flags: 16, health: 20, progress: 18, counter: 12 }),
  rechargeWidget: Object.freeze({
    bytes: 384, index: 4, health: 300, progress: 304,
    type: 0, rarity: 1, visible: 24, counter: 20, state: 376,
  }),
  talents: Object.freeze({ count: 112, treeStride: 56 }),
  loadout: Object.freeze({ count: 20, slots: 20, bytes: 44, descriptorBytes: 2, zoom: 40 }),
  loadingUi: Object.freeze({
    alpha: Object.freeze([5091820, 5091896, 5091968, 5092040]),
    connectingAuxiliary: 5091900,
  }),
  debugger: Object.freeze({
    worldReaderQueue: 0xff516, worldReaderInstall: 0x10bd0c,
    worldReaderDelta: 0x10bd1e, worldReaderPosition: 0x10e5ba,
  }),
  inventory: Object.freeze({ types: 119, rarities: 10 }),
  renderer: Object.freeze({
    ownerOffset: 28296, entityCapacity: 156, lightningCount: 164, lightningEffects: 172,
    lightningBytes: 32, lightningCreated: 0,
    cameraX: 4, cameraY: 8, cameraZoom: 12, cameraWidth: 20, cameraHeight: 24,
    monotonicMilliseconds: 7400, unixSeconds: 7376,
  }),
});
