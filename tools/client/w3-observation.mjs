import assert from 'node:assert/strict';
import { readWorld, readWorldScene } from './world-observation.mjs';
import { readCombatScene } from './w2-observation.mjs';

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
