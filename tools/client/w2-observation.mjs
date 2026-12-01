// Read-only observations tied to docs/protocol/combat-projection.md's frozen
// artifact. No network/UI handler is called and no Wasm memory is written.
export async function readCombatScene(page) {
  return page.evaluate(() => {
    const root = 5277400;
    const u32 = (p) => Module.HEAPU32[p >>> 2];
    const result = [];
    for (let group = 0; group < 64; ++group) {
      const chunk = u32(root + 1512 + group * 4);
      if (!chunk || chunk + 512 * 408 > Module.HEAPU8.length) continue;
      for (let index = 0; index < 512; ++index) {
        const entity = chunk + index * 408;
        const handle = u32(entity + 28);
        if (handle <= 32767 || (handle & 32767) !== group * 512 + index) continue;
        const transform = u32(entity + 72);
        if (!transform) continue;
        const petal = u32(entity + 76), health = u32(entity + 80);
        const style = u32(entity + 84), mob = u32(entity + 96), drop = u32(entity + 100);
        const petalOwner = (Module.HEAPU8[entity + 59] & 64) ? u32(entity + 148) : 0;
        result.push({
          handle, entity, player: u32(entity + 64), transform,
          gaze: u32(entity + 64) ? Module.HEAPU8[u32(entity + 64) + 20] : null,
          actions: u32(entity + 64) ? u32(u32(entity + 64) + 12) & 3 : null,
          faceRender: u32(entity + 64) ? {
            mouth: Module.HEAPF32[(u32(entity + 64) + 296) >>> 2],
            expression: Module.HEAPF32[(u32(entity + 64) + 300) >>> 2],
            poison: Module.HEAPF32[(u32(entity + 64) + 316) >>> 2],
            dandelion: Module.HEAPF32[(u32(entity + 64) + 320) >>> 2],
            otherTint: Module.HEAPF32[(u32(entity + 64) + 324) >>> 2],
          } : null,
          equipment: u32(entity + 64) ? Array.from({ length: 20 }, (_, slot) => ({
            type: Module.HEAPU8[u32(entity + 64) + 80 + slot * 2],
            rarity: Module.HEAPU8[u32(entity + 64) + 81 + slot * 2],
          })) : null,
          style: style ? {
            pointer: style, flags: Module.HEAPU8[style + 12],
            type: Module.HEAPU8[style + 13], visible: Module.HEAPU8[style + 24],
          } : null,
          x: Module.HEAPF32[(transform + 28) >>> 2],
          y: Module.HEAPF32[(transform + 24) >>> 2],
          angle: Module.HEAPF64[(transform + 32) >>> 3],
          health: health ? Module.HEAPU8[health + 12] : null,
          secondaryHealth: health ? Module.HEAPU8[health + 13] : null,
          healthFlags: health ? Module.HEAPU8[health + 14] : null,
          petal: petal ? {
            pointer: petal, type: Module.HEAPU8[petal + 12],
            rarity: Module.HEAPU8[petal + 13], renderer: u32(petal + 24),
            owner: petalOwner ? u32(petalOwner + 28) : 0,
          } : null,
          mob: mob ? {
            pointer: mob, type: Module.HEAPU8[mob + 12],
            rarity: Module.HEAPU8[mob + 13], renderer: u32(mob + 32),
          } : null,
          drop: drop ? {
            pointer: drop, type: Module.HEAPU8[drop + 12],
            rarity: Module.HEAPU8[drop + 13], variant: Module.HEAPU8[drop + 14],
            collected: Module.HEAPU8[drop + 15], target: u32(drop + 16),
            renderer: u32(drop + 32),
          } : null,
        });
      }
    }
    const recharge = Array.from({ length: u32(root + 160) }, (_, index) => {
      const slot = u32(u32(root + 168) + index * 4);
      return {
        slot: Module.HEAPU8[slot + 148],
        health: Module.HEAPU8[slot + 17],
        progress: Module.HEAPU16[(slot + 18) >>> 1],
      };
    });
    const rechargeWidgets = Array.from({ length: u32(5401672) }, (_, index) => {
      const widget = u32(5401680) + index * 384;
      return {
        slot: Module.HEAP32[(widget + 4) >>> 2],
        health: Module.HEAPF32[(widget + 300) >>> 2],
        progress: Module.HEAPF32[(widget + 304) >>> 2],
      };
    });
    const inventory = Array.from(Module.HEAPU32.subarray(5429328 >>> 2, (5429328 >>> 2) + 1190));
    return {
      entities: result,
      recharge,
      rechargeWidgets,
      inventory,
      nonzeroInventory: inventory.flatMap((count, index) => count ? [{ type: Math.floor(index / 10), rarity: index % 10, count }] : []),
      now: performance.now(),
      lastDraw: window.__worldProbe.canvasLastDraw,
      labels: { ...window.__worldProbe.labelLastSeen },
    };
  });
}
