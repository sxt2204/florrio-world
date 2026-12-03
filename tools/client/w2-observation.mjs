// Read-only observations tied to docs/protocol/combat-projection.md's frozen
// artifact. No network/UI handler is called and no Wasm memory is written.
export async function readCombatScene(page) {
  return page.evaluate(() => {
    const root = 5277400;
    const u32 = (p) => Module.HEAPU32[p >>> 2];
    const componentRoot = u32(u32(root + 1512));
    const webs = new Map();
    // Component 28/f1476 is stored in a handle hash table, not entity+160.
    for (let index = 0; index < Math.min(u32(componentRoot + 1220), 32768); ++index) {
      const pointer = u32(u32(componentRoot + 1228) + index * 4);
      if (!pointer) continue;
      const owner = u32(pointer);
      webs.set(owner, { pointer, flags: Module.HEAPU8[pointer + 12],
        opacity: Module.HEAPF32[(pointer + 20) >>> 2] });
    }
    const result = [];
    for (let group = 0; group < 64; ++group) {
      const chunk = u32(root + 1512 + group * 4);
      if (!chunk || chunk + 512 * 408 > Module.HEAPU8.length) continue;
      for (let index = 0; index < 512; ++index) {
        // Slot zero is the original client's fallback entity. The local host
        // reserves it, and stale sentinel components are not world entities.
        if (group === 0 && index === 0) continue;
        const entity = chunk + index * 408;
        const handle = u32(entity + 28);
        if (handle <= 32767 || (handle & 32767) !== group * 512 + index) continue;
        const transform = u32(entity + 72);
        if (!transform) continue;
        const petal = u32(entity + 76), health = u32(entity + 80);
        const radius = u32(entity + 68), projectile = u32(entity + 88);
        const style = u32(entity + 84), mob = u32(entity + 96), drop = u32(entity + 100);
        const effects = u32(entity + 108);
        const petalOwner = (Module.HEAPU8[entity + 59] & 64) ? u32(entity + 148) : 0;
        const transformFollow = (Module.HEAPU8[entity + 59] & 64) ? u32(entity + 136) : 0;
        result.push({
          handle, entity, player: u32(entity + 64), transform,
          radius: radius ? Module.HEAPF32[(radius + 16) >>> 2] : null,
          effectFlags: effects ? Module.HEAPU16[(effects + 12) >>> 1] : 0,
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
          transformFollow: transformFollow ? u32(transformFollow + 28) : 0,
          worldTransform: {
            valid: Boolean(Module.HEAPU8[transform + 352]),
            x: Module.HEAPF64[(transform + 360) >>> 3],
            y: Module.HEAPF64[(transform + 368) >>> 3],
            angle: Module.HEAPF64[(transform + 376) >>> 3],
          },
          health: health ? Module.HEAPU8[health + 12] : null,
          secondaryHealth: health ? Module.HEAPU8[health + 13] : null,
          healthFlags: health ? Module.HEAPU8[health + 14] : null,
          petal: petal ? {
            pointer: petal, type: Module.HEAPU8[petal + 12],
            rarity: Module.HEAPU8[petal + 13], renderer: u32(petal + 24),
            owner: petalOwner ? u32(petalOwner + 28) : 0,
          } : null,
          nativeProjectile: projectile ? {
            pointer: projectile, flags: Module.HEAPU8[projectile + 12],
            type: Module.HEAPU8[projectile + 13], renderer: u32(projectile + 24),
            vtable: u32(projectile + 24) ? u32(u32(projectile + 24)) : 0,
            source: petalOwner ? u32(petalOwner + 28) : 0,
          } : null,
          nativeWeb: webs.has(entity) ? { ...webs.get(entity),
            source: petalOwner ? u32(petalOwner + 28) : 0 } : null,
          mob: mob ? {
            pointer: mob, type: Module.HEAPU8[mob + 12],
            rarity: Module.HEAPU8[mob + 13], renderer: u32(mob + 32),
          } : null,
          drop: drop ? {
            pointer: drop, type: Module.HEAPU8[drop + 12],
            rarity: Module.HEAPU8[drop + 13], variant: Module.HEAPU8[drop + 14],
            collected: Module.HEAPU8[drop + 15], count: u32(drop + 16),
            renderer: u32(drop + 32),
          } : null,
        });
      }
    }
    const recharge = Array.from({ length: u32(root + 160) }, (_, index) => {
      const slot = u32(u32(root + 168) + index * 4);
      return {
        slot: Module.HEAPU8[slot + 148],
        flags: Module.HEAPU8[slot + 16],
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
    const rendererOwner = u32(root + 1396);
    const renderer = rendererOwner ? rendererOwner + 25520 : 0;
    const lightningEffects = renderer ? Array.from(
      { length: Math.min(u32(renderer + 164), 4096) }, (_, index) => {
        const effect = u32(renderer + 172) + index * 32;
        return { pointer: effect, created: Module.HEAPF64[effect >>> 3] };
      }) : [];
    return {
      entities: result,
      memoryRoots: { root, componentRoot, webCount: u32(componentRoot + 1220),
        rendererOwner, renderer },
      nativeWebPathReady: Boolean(Module.HEAPU8[4422616]),
      lightningEffects,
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

// Observe original Canvas calls without issuing a draw or changing arguments.
// The frozen client expands Lightning's 2.5-unit stroke to a filled Path2D.
// Sample pixels immediately after that original draw, before the next clear.
export async function installNativeCanvasProbe(page) {
  await page.evaluate(() => {
    const paths = new WeakMap(), current = new WeakMap(), circles = new WeakMap();
    const sourceIds = new WeakMap();
    let nextSourceId = 1;
    const strokes = [], dots = [], discs = [], draws = [], images = [], stats = {};
    const observePath = (prototype, storage, name) => {
      const original = prototype[name];
      prototype[name] = function(...args) {
        const [x, y] = args.slice(-2);
        const points = storage.get(this) ?? [];
        if (Number.isFinite(x) && Number.isFinite(y) && points.length < 512) {
          points.push({ command: name, x, y, args });
        }
        storage.set(this, points);
        return original.apply(this, args);
      };
    };
    for (const name of ['moveTo', 'lineTo', 'quadraticCurveTo', 'bezierCurveTo']) {
      observePath(Path2D.prototype, paths, name);
      observePath(CanvasRenderingContext2D.prototype, current, name);
    }
    const beginPath = CanvasRenderingContext2D.prototype.beginPath;
    CanvasRenderingContext2D.prototype.beginPath = function(...args) {
      current.set(this, []);
      circles.set(this, []);
      return beginPath.apply(this, args);
    };
    const arc = CanvasRenderingContext2D.prototype.arc;
    CanvasRenderingContext2D.prototype.arc = function(...args) {
      const values = circles.get(this) ?? [];
      values.push(args);
      circles.set(this, values);
      return arc.apply(this, args);
    };
    const drawImage = CanvasRenderingContext2D.prototype.drawImage;
    CanvasRenderingContext2D.prototype.drawImage = function(...args) {
      const result = drawImage.apply(this, args);
      if (this.canvas.id === 'canvas' && this.globalAlpha > 0.01) {
        const [source] = args;
        if (!sourceIds.has(source)) sourceIds.set(source, nextSourceId++);
        const destination = args.length === 9 ? args.slice(5) : args.length === 5
          ? args.slice(1) : [...args.slice(1), source.width, source.height];
        const matrix = this.getTransform();
        const [x, y, width, height] = destination;
        const centerX = matrix.a * (x + width / 2) + matrix.c * (y + height / 2) + matrix.e;
        const centerY = matrix.b * (x + width / 2) + matrix.d * (y + height / 2) + matrix.f;
        const originPixel = matrix.e >= 0 && matrix.f >= 0 &&
          matrix.e < this.canvas.width && matrix.f < this.canvas.height
          ? Array.from(this.getImageData(Math.round(matrix.e), Math.round(matrix.f), 1, 1).data)
          : null;
        images.push({ now: performance.now(), alpha: this.globalAlpha,
          source: { id: sourceIds.get(source), type: source.constructor.name,
            width: source.width, height: source.height },
          destination, centerX, centerY, originPixel,
          matrix: [matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f] });
        if (images.length > 2000) images.splice(0, images.length - 2000);
      }
      return result;
    };
    const observeDraw = method => {
      const original = CanvasRenderingContext2D.prototype[method];
      CanvasRenderingContext2D.prototype[method] = function(...args) {
        const result = original.apply(this, args);
        const points = args[0] instanceof Path2D ? paths.get(args[0]) : current.get(this);
        const style = method === 'fill' ? this.fillStyle : this.strokeStyle;
        const key = `${method}|${style}|${this.lineWidth}|${args[0]?.constructor.name ?? 'current'}|${points?.length ?? 0}`;
        stats[key] = (stats[key] ?? 0) + 1;
        if (this.canvas.id === 'canvas') {
          const matrix = this.getTransform();
          const transform = [matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f];
          if (method === 'fill' && !(args[0] instanceof Path2D)) {
            for (const [x, y, radius, from, to] of circles.get(this) ?? []) {
              if (radius < 0.1 || radius > 80 || Math.abs(to - from - Math.PI * 2) > 0.001) continue;
              const screenX = matrix.a * x + matrix.c * y + matrix.e;
              const screenY = matrix.b * x + matrix.d * y + matrix.f;
              if (screenX < 0 || screenY < 0 || screenX >= this.canvas.width || screenY >= this.canvas.height) continue;
              const pixel = Array.from(this.getImageData(Math.round(screenX), Math.round(screenY), 1, 1).data);
              discs.push({ now: performance.now(), style, alpha: this.globalAlpha, radius,
                x, y, screenX, screenY, pixel, matrix: transform });
            }
            if (discs.length > 2000) discs.splice(0, discs.length - 2000);
          }
          if (this.globalAlpha > 0.01 && (args[0] instanceof Path2D ||
              (points?.length > 1 && points.length < 512))) {
            const xs = points?.map(point => point.x), ys = points?.map(point => point.y);
            draws.push({ now: performance.now(), method, style, alpha: this.globalAlpha,
              path: args[0] instanceof Path2D,
              bounds: xs?.length ? { minX: Math.min(...xs), maxX: Math.max(...xs),
                minY: Math.min(...ys), maxY: Math.max(...ys) } : null,
              first: points?.[0], count: points?.length ?? 0, matrix: transform });
            if (draws.length > 2000) draws.splice(0, draws.length - 2000);
          }
        }
        if (method === 'fill' && this.canvas.id === 'canvas' && style === '#000000' &&
            Math.abs(this.globalAlpha - 0.2) < 0.001) {
          const matrix = this.getTransform();
          for (const [x, y, radius, from, to] of circles.get(this) ?? []) {
            if (Math.abs(to - from - Math.PI * 2) > 0.001) continue;
            const screenX = matrix.a * x + matrix.c * y + matrix.e;
            const screenY = matrix.b * x + matrix.d * y + matrix.f;
            const pixel = Array.from(this.getImageData(Math.round(screenX), Math.round(screenY), 1, 1).data);
            dots.push({ now: performance.now(), alpha: this.globalAlpha, radius, x: screenX, y: screenY,
              pixel, matrix: [matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f] });
          }
          if (dots.length > 1000) dots.splice(0, dots.length - 1000);
        }
        if (!points || points.length < 2 ||
            !/^(?:#fff(?:fff)?|rgba?\(255,\s*255,\s*255(?:,|\)))/i.test(style)) return result;
        // The outline has two rounded end caps, each four quadratic pieces.
        // Opposite cap endpoints measure the original width and their midpoint
        // recovers the command-73 endpoint without depending on ctx.lineWidth.
        const caps = [];
        for (let index = 1; index < points.length; ++index) {
          if (points[index].command !== 'quadraticCurveTo') continue;
          const begin = index;
          while (index + 1 < points.length && points[index + 1].command === 'quadraticCurveTo') ++index;
          if (index - begin !== 3) continue;
          const from = points[begin - 1], to = points[index];
          caps.push({ x: (from.x + to.x) / 2, y: (from.y + to.y) / 2,
            width: Math.hypot(to.x - from.x, to.y - from.y) });
        }
        if (method === 'fill' && (caps.length !== 2 ||
            caps.some(cap => Math.abs(cap.width - 2.5) > 0.01))) return result;
        if (method === 'stroke' && Math.abs(this.lineWidth - 2.5) > 0.001) return result;
        const matrix = this.getTransform();
        const screen = points.map(point => ({
          x: matrix.a * point.x + matrix.c * point.y + matrix.e,
          y: matrix.b * point.x + matrix.d * point.y + matrix.f,
        }));
        let whitePixels = 0, sampledPixels = 0;
        for (let index = 1; index < screen.length; ++index) {
          if (points[index].command !== 'lineTo') continue;
          const from = screen[index - 1], to = screen[index];
          const samples = Math.min(200, Math.max(1, Math.ceil(Math.hypot(to.x - from.x, to.y - from.y))));
          for (let sample = 0; sample <= samples; ++sample) {
            const x = Math.round(from.x + (to.x - from.x) * sample / samples);
            const y = Math.round(from.y + (to.y - from.y) * sample / samples);
            if (x < 0 || y < 0 || x >= this.canvas.width || y >= this.canvas.height) continue;
            const [r, g, b, a] = this.getImageData(x, y, 1, 1).data;
            ++sampledPixels;
            if (r > 220 && g > 220 && b > 220 && a > 240) ++whitePixels;
          }
        }
        strokes.push({ method, now: performance.now(), alpha: this.globalAlpha,
          width: method === 'fill' ? (caps[0].width + caps[1].width) / 2 : this.lineWidth,
          endpoints: method === 'fill' ? [caps[1], caps[0]] : [points[0], points.at(-1)],
          canvas: { id: this.canvas.id, width: this.canvas.width, height: this.canvas.height },
          points, matrix: [matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f],
          whitePixels, sampledPixels });
        if (strokes.length > 1000) strokes.splice(0, strokes.length - 1000);
        return result;
      };
    };
    observeDraw('fill');
    observeDraw('stroke');
    window.__nativeCanvasProbe = { strokes, dots, discs, draws, images, stats };
  });
}

export async function readNativeCanvasProbe(page) {
  return page.evaluate(() => ({ now: performance.now(),
    strokes: window.__nativeCanvasProbe.strokes, dots: window.__nativeCanvasProbe.dots,
    discs: window.__nativeCanvasProbe.discs, draws: window.__nativeCanvasProbe.draws,
    images: window.__nativeCanvasProbe.images,
    stats: window.__nativeCanvasProbe.stats }));
}
