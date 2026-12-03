import assert from 'node:assert/strict';
import { readWorld, readWorldScene } from './world-observation.mjs';
import { readCombatScene } from './w2-observation.mjs';

// f1478 registers portal components in the ECS owner's +892/+900. f1430 renders them;
// the flower draw state passed to f633 starts at player component+272.
export async function readPortalScene(page) {
  return page.evaluate(() => {
    const root = 5277400;
    const u32 = (p) => Module.HEAPU32[p >>> 2];
    const chunk = u32(root + 1512);
    const entity = chunk + 408;
    const ecs = u32(entity);
    const portals = Array.from({ length: u32(ecs + 892) }, (_, index) => {
      const component = u32(u32(ecs + 900) + index * 4);
      const entity = u32(component);
      const transform = u32(entity + 72);
      const style = u32(entity + 84);
      return {
        handle: u32(entity + 28),
        rgb: Array.from(Module.HEAPU8.subarray(component + 12, component + 15)),
        x: Module.HEAPF32[(transform + 28) >>> 2],
        y: Module.HEAPF32[(transform + 24) >>> 2],
        layer: Module.HEAPU8[style + 13],
        phase: Module.HEAPF64[(component + 24) >>> 3],
      };
    });
    const player = u32(entity + 64);
    const canvas = document.getElementById('canvas');
    const pixels = canvas.getContext('2d').getImageData(500, 320, 280, 260).data;
    let whitePixels = 0;
    for (let index = 0; index < pixels.length; index += 4) {
      if (pixels[index] > 225 && pixels[index + 1] > 225 && pixels[index + 2] > 225) ++whitePixels;
    }
    return {
      portals,
      whitePixels,
      player: player
        ? {
            handle: u32(entity + 28),
            flags: u32(player + 12),
            rotation: Module.HEAPF32[(player + 308) >>> 2],
            spin: Module.HEAPF32[(player + 312) >>> 2],
          }
        : null,
    };
  });
}

// The existing observers only read the frozen client. This wrapper removes the
// W1 fixture's Garden-only predicate and checks each actual map resource.
export async function waitMapScene(page, mapType, { followedHandle, timeout = 15000 } = {}) {
  const deadline = Date.now() + timeout;
  let world, scene, combat;
  do {
    [world, scene, combat] = await Promise.all([
      readWorld(page),
      readWorldScene(page),
      readCombatScene(page),
    ]);
    const errors = await page.evaluate(() =>
      window.__worldProbe.events.filter((event) => ['error', 'rejection'].includes(event.event)),
    );
    assert.deepEqual(errors, [], 'The frozen client raised a runtime error');
    const controlled = combat.entities.find((entity) => entity.handle === world.followedHandle);
    if (
      world.mapType === mapType &&
      world.mapAsset &&
      world.mapInitialized &&
      world.viewCount === 1 &&
      world.regionCount === 1 &&
      world.now - world.lastDraw < 500 &&
      combat.now - (combat.labels['Loading...'] ?? -Infinity) > 500 &&
      combat.now - (combat.labels['Connecting...'] ?? -Infinity) > 500 &&
      scene.opaquePixels > 70000 &&
      scene.colors > 5 &&
      (!followedHandle || world.followedHandle === followedHandle) &&
      controlled?.player &&
      controlled.health > 0
    ) {
      return { world, scene, combat };
    }
    await new Promise((resolve) => setTimeout(resolve, 80));
  } while (Date.now() < deadline);
  throw new Error(`Map ${mapType} did not render: ${JSON.stringify({ world, scene })}`);
}
