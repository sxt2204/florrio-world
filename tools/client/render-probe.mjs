import { startWorldHost } from './serve.mjs';
import { launchBrowser, observedPage, readRuntime } from './browser.mjs';
import { mkdir, writeFile } from 'node:fs/promises';
import { runtimeLayout } from './runtime-layout.mjs';
const output = 'reports/local/render-probe';
await mkdir(output, { recursive: true });
const host = await startWorldHost({
  nativeBinary: new URL('../../build/world/native/world_host_dev', import.meta.url).pathname,
});
const browser = await launchBrowser();
try {
  const observed = await observedPage(browser, host.url);
  const { page } = observed;
  const debug = await page.context().newCDPSession(page);
  debug.on('Debugger.paused', async (event) => {
    console.log(
      'arc-paused',
      JSON.stringify(
        event.callFrames.slice(0, 8).map((f) => ({ name: f.functionName, location: f.location })),
      ),
    );
    for (const frame of event.callFrames.slice(0, 4)) {
      const scope = frame.scopeChain.find((s) => s.type === 'local');
      if (!scope) continue;
      const vars = (
        await debug.send('Runtime.getProperties', {
          objectId: scope.object.objectId,
          ownProperties: true,
        })
      ).result;
      const locals = {};
      for (const v of vars) {
        if (v.value?.objectId) {
          const inner = (
            await debug.send('Runtime.getProperties', {
              objectId: v.value.objectId,
              ownProperties: true,
            })
          ).result;
          locals[v.name] = inner.find((p) => p.name === 'value')?.value?.value;
        }
      }
      console.log('arc-locals', frame.functionName, JSON.stringify(locals));
    }
    console.log(
      'arc-memory',
      JSON.stringify(
        (
          await debug.send('Runtime.evaluate', {
            expression: `(${(layout => {
              const u32 = address => Module.HEAPU32[address >>> 2];
              const entity = u32(layout.globals.world + layout.world.entityChunks) + layout.entity.bytes;
              const radius = u32(entity + layout.entity.radius);
              const renderer = u32(layout.globals.world + layout.world.rendererOwner) + layout.renderer.ownerOffset;
              return { entity, radius, renderer,
                radiusFloats: Array.from(Module.HEAPF32.slice(radius >>> 2, (radius + 40) >>> 2)),
                rendererFloats: Array.from(Module.HEAPF32.slice(renderer >>> 2, (renderer + 32) >>> 2)) };
            }).toString()})(${JSON.stringify(runtimeLayout)})`,
            returnByValue: true,
          })
        ).result.value,
      ),
    );
    await debug.send('Debugger.resume');
  });
  await debug.send('Debugger.enable');
  await page.evaluate(layout => {
    const arc = CanvasRenderingContext2D.prototype.arc;
    CanvasRenderingContext2D.prototype.arc = function (...args) {
      if (args[2] < 0 && !window.__negativeArc) {
        const u32 = (a) => Module.HEAPU32[a >>> 2], root = layout.globals.world;
        const region = u32(root + layout.world.regions) ? u32(u32(root + layout.world.regions)) : 0,
          asset = region ? u32(region + layout.region.asset) : 0;
        const player = u32(root + layout.world.entityChunks) + layout.entity.bytes,
          radius = u32(player + layout.entity.radius),
          view = u32(root + layout.world.views) ? u32(u32(root + layout.world.views)) : 0;
        window.__negativeArc = {
          args,
          alpha: this.globalAlpha,
          style: this.fillStyle,
          canvas: { id: this.canvas.id, width: this.canvas.width, height: this.canvas.height },
          region,
          asset,
          mapWords: asset
            ? Array.from(Module.HEAPU32.slice((asset + 112) >>> 2, (asset + 160) >>> 2))
            : [],
          player,
          radius,
          radiusBytes: Array.from(Module.HEAPU8.slice(radius, radius + 36)),
          view,
          viewFloats: view
            ? Array.from(Module.HEAPF32.slice((view + 44) >>> 2, (view + 152) >>> 2))
            : [],
        };
        debugger;
      }
      return arc.apply(this, args);
    };
  }, runtimeLayout);
  await page.waitForTimeout(800);
  await page.mouse.click(640, 397);
  await page.waitForTimeout(1500);
  const cdp = await page.context().newCDPSession(page);
  await cdp.send('Profiler.enable');
  await cdp.send('Profiler.setSamplingInterval', { interval: 100 });
  await page.evaluate(() => {
    window.__renderCalls = {};
    for (const name of ['fillRect', 'drawImage', 'fill', 'stroke', 'clearRect']) {
      const original = CanvasRenderingContext2D.prototype[name];
      CanvasRenderingContext2D.prototype[name] = function (...args) {
        const key = [
          this.canvas.id || 'offscreen',
          this.canvas.width,
          this.canvas.height,
          name,
        ].join(':');
        const item = (window.__renderCalls[key] ??= {
          count: 0,
          args: args.map((a) =>
            typeof a === 'object'
              ? { kind: a?.constructor.name, width: a?.width, height: a?.height }
              : a,
          ),
          style: this.fillStyle,
          alpha: this.globalAlpha,
          stack: new Error().stack,
        });
        ++item.count;
        return original.apply(this, args);
      };
    }
  });
  await cdp.send('Profiler.start');
  await page.waitForTimeout(2500);
  const { profile } = await cdp.send('Profiler.stop');
  await page.screenshot({ path: output + '/scene.png' });
  const report = {
    runtime: await readRuntime(page),
    negativeArc: await page.evaluate(() => window.__negativeArc),
    calls: await page.evaluate(() => window.__renderCalls),
    world: await page.evaluate(layout => {
      const root = layout.globals.world, u32 = (a) => Module.HEAPU32[a >>> 2];
      return {
        regionCount: u32(root + layout.world.regionCount),
        regionArray: u32(root + layout.world.regions),
        viewCount: u32(root + layout.world.viewCount),
        viewArray: u32(root + layout.world.views),
      };
    }, runtimeLayout),
  };
  await writeFile(output + '/cpu.cpuprofile', JSON.stringify(profile));
  await writeFile(output + '/report.json', JSON.stringify(report, null, 2));
  console.log(
    JSON.stringify(
      {
        world: report.world,
        calls: report.calls,
        hot: profile.nodes
          .filter((n) => n.hitCount)
          .sort((a, b) => b.hitCount - a.hitCount)
          .slice(0, 35)
          .map((n) => ({
            id: n.id,
            name: n.callFrame.functionName,
            hits: n.hitCount,
            url: n.callFrame.url,
          })),
      },
      null,
      2,
    ),
  );
} finally {
  await browser.close();
  await host.close();
}
