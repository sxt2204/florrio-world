import { buildHash } from './protocol.mjs';

// Read-only diagnostic layout for build c9b02d71bd011d0b9e33907249e177901f06351b.
// Field stores: original f1411/f2417; getters: f656/f751/f858/f1011,
// f1115-f1117/f1274-f1279/f1585-f1588; rendering: f878/f1578/f1920/f2256/f2044.
// Evidence: reference/c9b02d71/evidence/runtime/runtime-layout.json.
export const codecLayout = Object.freeze({
  tableExport: 'yg', clientCodecSlot: 1530, serverCodecSlot: 1531,
});

export const runtimeLayout = Object.freeze({
  buildHash,
  source: 'reference/c9b02d71/client.wasm',
  wasmSha256: 'e6378379734262f2f264a5174fb98682aad96ae79ee98b687af23cd353e4b079',
  importFunctionCount: 362,
  exports: Object.freeze({ memory: 'Nf', constructors: 'Of', allocate: 'Qf', release: 'Pf' }),
  functions: Object.freeze({
    round: 378, pow: 485, updateExperience: 2588, bodyDamage: 1299, statistics: 2054,
    mobDefinition: 488, drawEntity: 1578, drawFly: 5905,
  }),
  globals: Object.freeze({
    world: 5076552, active: 5076544, connectingAlpha: 4612568,
    rechargeWidgetCount: 5172076, rechargeWidgets: 5172084,
    inventory: 4662272, nativeWebPathReady: 4591020,
    transition: 4611992, iris: 5624160,
    totalExperience: 4662256, displayedLevel: 4673836, experienceRemainder: 4673840,
    talents: 4667032, visitedMaps: 4672612,
    connected: 4673992, profileInitialized: 4674000, profileRequested: 4674001,
    profileReady: 4674002, hasPasskey: 4673811, passkeySkipped: 4651233,
    restricted: 4672744, restrictedUntil: 4672736,
    settingsInitialized: 5621204, autoSave: 5621188, selectedLoadout: 4554888,
    loadouts: 5620240, talentTreeX: 4654544, talentTreeY: 4654548, talentTreePan: 5078948,
    canvasCommandBytes: 4731532, canvasCommands: 4731540, mobRarityScale: 4471804,
  }),
  world: Object.freeze({
    entityChunks: 1512, viewCount: 560, views: 568, regionCount: 1160, regions: 1168,
    componentOwner: 1388, rendererOwner: 1396, clockPresent: 8,
    maxTick: 1352, latestTick: 1356, requestAck: 1436,
  }),
  ecs: Object.freeze({ rechargeCount: 152, recharge: 160,
    webCount: 676, webs: 684, portalCount: 948, portals: 956,
    // f1588's mob-state animation table (component 8), separate from segment.
    animationControl: 372, animationEntries: 376, animationMask: 384 }),
  entity: Object.freeze({
    bytes: 408, chunkCount: 64, chunkSize: 512, indexMask: 32767, chunkShift: 9,
    handle: 28, player: 72, radius: 64, transform: 80, petal: 84, health: 76,
    style: 68, projectile: 108, effects: 88, mob: 100, drop: 104, segment: 96,
    linkedFlags: 60, linkedMask: 2, petalOwner: 148, transformFollow: 136,
    animationFlags: 57, animationMask: 128, // Component 8 / mob_state presence.
  }),
  transform: Object.freeze({
    parent: 16, x: 40, y: 12, angle: 32,
    worldValid: 352, worldX: 360, worldY: 368, worldAngle: 376,
  }),
  player: Object.freeze({
    flags: 16, gaze: 12, equipment: 40, equipmentSlots: 20, descriptorBytes: 2, talents: 25,
    // f1578 passes player+272 to f636; its local-1 face-cache fields retain these offsets.
    mouth: 296, expression: 300, rotation: 308, spin: 312,
    poison: 316, dandelion: 320, otherTint: 324,
  }),
  // f1267 normalizes bytes13/14 as health/shield; byte12 mask0x02 gates bars.
  health: Object.freeze({ amount: 13, shield: 14, flags: 12 }),
  radius: Object.freeze({ value: 16 }),
  effects: Object.freeze({ flags: 12 }),
  style: Object.freeze({ flags: 13, layer: 12, visible: 24 }),
  petal: Object.freeze({ type: 13, rarity: 14, renderer: 24 }),
  projectile: Object.freeze({
    flags: 13, type: 12, renderer: 24,
    // Original f1578 installs these tables for native projectile types 1, 2, 5, 6, 8.
    vtables: Object.freeze({ dandelion: 4501404, hornet: 4471132, bumble: 4501424,
      mantis: 4501444, shell: 4501464 }),
  }),
  mob: Object.freeze({ type: 12, rarity: 13, renderer: 32,
    vtables: Object.freeze({ leech: 4472056 }) }),
  wormRenderer: Object.freeze({ mouth: 24, trailPoints: 40, fade: 124 }),
  drop: Object.freeze({ type: 16, rarity: 17, variant: 18, collected: 19, count: 12, renderer: 32 }),
  web: Object.freeze({ flags: 12, opacity: 20 }),
  portal: Object.freeze({ rgb: 12, colorBytes: 3, phase: 24 }),
  region: Object.freeze({ type: 16, asset: 24, initialized: 60 }),
  view: Object.freeze({ flags: 80, followedEntity: 160, cameraX: 120, cameraY: 40, zoom: 112 }),
  recharge: Object.freeze({ index: 145, flags: 12, health: 144, progress: 14, counter: 148 }),
  rechargeWidget: Object.freeze({
    bytes: 384, index: 4, health: 300, progress: 304,
    type: 0, rarity: 1, visible: 24, counter: 20, state: 376,
  }),
  talents: Object.freeze({ count: 112, treeStride: 56 }),
  loadout: Object.freeze({ count: 20, slots: 20, bytes: 44, descriptorBytes: 2, zoom: 40 }),
  loadingUi: Object.freeze({
    alpha: Object.freeze([4612492, 4612568, 4612640, 4612712]),
    connectingAuxiliary: 4612572,
  }),
  debugger: Object.freeze({
    worldReaderQueue: 0xf794c, worldReaderInstall: 0xf863d,
    worldReaderDelta: 0xf8651, worldReaderPosition: 0x10632f,
  }),
  inventory: Object.freeze({ types: 119, rarities: 10 }),
  renderer: Object.freeze({
    ownerOffset: 28304, entityCapacity: 156, lightningCount: 164, lightningEffects: 172,
    lightningBytes: 32, lightningCreated: 0,
    cameraX: 4, cameraY: 8, cameraZoom: 12, cameraWidth: 20, cameraHeight: 24,
    monotonicMilliseconds: 0, unixSeconds: 48,
  }),
});
