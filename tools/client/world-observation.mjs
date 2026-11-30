// Read-only current-build addresses, tied to docs/protocol/projection.md.
export async function readWorld(page) {
  return page.evaluate(() => {
    const root = 5277400,
      u32 = (address) => Module.HEAPU32[address >>> 2];
    const chunk = u32(root + 1512),
      entity = chunk ? chunk + 408 : 0;
    const transform = entity ? u32(entity + 72) : 0;
    const appearance = entity ? u32(entity + 80) : 0;
    const gateArray = u32(root + 1112),
      view = gateArray ? u32(gateArray) : 0;
    const regionArray = u32(root + 988),
      region = regionArray ? u32(regionArray) : 0;
    const owner = u32(root + 1396),
      renderer = owner ? owner + 25520 : 0;
    return {
      active: Module.HEAPU8[5277392],
      viewCount: u32(root + 1104),
      regionCount: u32(root + 980),
      region,
      mapType: region ? Module.HEAPU16[(region + 12) >>> 1] : null,
      mapAsset: region ? u32(region + 20) : 0,
      mapInitialized: region ? Module.HEAPU8[region + 60] : 0,
      renderEntityCapacity: renderer ? u32(renderer + 156) : 0,
      maxTick: u32(root + 1352),
      latestTick: u32(root + 1356),
      requestAck: u32(root + 1436),
      handle: entity ? u32(entity + 28) : 0,
      transform,
      parentHandle: transform && u32(transform + 12) ? u32(u32(transform + 12) + 28) : 0,
      // Component 4 stores the vertical component first (+24) and the horizontal
      // one second (+28); f1938 pairs the second with camera+144 for screen x.
      x: transform ? Module.HEAPF32[(transform + 28) >>> 2] : null,
      y: transform ? Module.HEAPF32[(transform + 24) >>> 2] : null,
      appearance,
      visibleAmount: appearance ? Module.HEAPU8[appearance + 12] : null,
      view,
      viewFlags: view ? Module.HEAPU8[view + 44] : null,
      followedEntity: view ? u32(view + 52) : 0,
      followedHandle: view && u32(view + 52) ? u32(u32(view + 52) + 28) : 0,
      cameraX: view ? Module.HEAPF32[(view + 144) >>> 2] : null,
      cameraY: view ? Module.HEAPF32[(view + 120) >>> 2] : null,
      connectingAlpha: Module.HEAPF32[5104680 >>> 2],
      now: performance.now(),
      lastDraw: window.__worldProbe.canvasLastDraw,
    };
  });
}

export async function waitWorld(page, predicate, description, timeout = 10000) {
  const deadline = Date.now() + timeout;
  let value;
  do {
    value = await readWorld(page);
    if (predicate(value)) return value;
    const failures = await page.evaluate(() =>
      window.__worldProbe.events.filter((event) => ['error', 'rejection'].includes(event.event)),
    );
    if (failures.length) throw new Error(`Original runtime failed: ${JSON.stringify(failures)}`);
    await new Promise((resolve) => setTimeout(resolve, 50));
  } while (Date.now() < deadline);
  throw new Error(`Timed out: ${description}: ${JSON.stringify(value)}`);
}

// Observe the original canvas. The center crop excludes the profile avatar,
// tutorial and hotbar so their pixels cannot stand in for a rendered player.
export async function readWorldScene(page) {
  return page.evaluate(() => {
    const canvas = Module.canvas,
      width = 280,
      height = 260;
    const pixels = canvas
      .getContext('2d')
      .getImageData((canvas.width - width) / 2, (canvas.height - height) / 2, width, height).data;
    let flowerPixels = 0,
      opaquePixels = 0,
      sumX = 0,
      sumY = 0;
    const colors = new Set();
    for (let i = 0; i < pixels.length; i += 4) {
      const [r, g, b, a] = pixels.subarray(i, i + 4);
      if (a > 240) ++opaquePixels;
      if (r > 180 && g > 130 && b < 150 && r > g * 1.03) {
        ++flowerPixels;
        const pixel = i / 4;
        sumX += pixel % width;
        sumY += Math.floor(pixel / width);
      }
      colors.add((r << 16) | (g << 8) | b);
    }
    // The player is projected at the camera centre, so its drawn pixels must be
    // centred in this crop; count alone would also accept an off-camera copy.
    const flowerOffset = flowerPixels
      ? {
          x: Math.round((sumX / flowerPixels - (width - 1) / 2) * 10) / 10,
          y: Math.round((sumY / flowerPixels - (height - 1) / 2) * 10) / 10,
        }
      : null;
    return {
      flowerPixels,
      flowerOffset,
      opaquePixels,
      colors: colors.size,
      crop: { width, height },
      gardenLabelLastSeen: window.__worldProbe.labelLastSeen.Garden ?? 0,
      now: performance.now(),
    };
  });
}

export async function waitVisibleWorld(page, player = true, timeout = 10000) {
  const deadline = Date.now() + timeout;
  let world, scene;
  do {
    world = await readWorld(page);
    scene = await readWorldScene(page);
    if (
      world.mapType === 1 &&
      world.mapAsset &&
      world.mapInitialized &&
      world.renderEntityCapacity > 0 &&
      world.now - world.lastDraw < 400 &&
      scene.now - scene.gardenLabelLastSeen < 400 &&
      scene.opaquePixels > 70000 &&
      scene.colors > 5 &&
      (!player ||
        (scene.flowerPixels > 100 &&
          scene.flowerOffset &&
          Math.abs(scene.flowerOffset.x) < 40 &&
          Math.abs(scene.flowerOffset.y) < 40))
    )
      return scene;
    const errors = await page.evaluate(() =>
      window.__worldProbe.events.filter((event) => ['error', 'rejection'].includes(event.event)),
    );
    if (errors.length)
      throw new Error(`Original world rendering failed: ${JSON.stringify(errors)}`);
    await new Promise((resolve) => setTimeout(resolve, 50));
  } while (Date.now() < deadline);
  throw new Error(`Original Garden/player pixels missing: ${JSON.stringify({ world, scene })}`);
}
