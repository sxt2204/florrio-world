import { startWorldHost } from './serve.mjs';
import { launchBrowser, observedPage, readRuntime } from './browser.mjs';
import { mkdir, writeFile } from 'node:fs/promises';
import { runtimeLayout } from './runtime-layout.mjs';
const host = await startWorldHost({
  nativeBinary: new URL('../../build/world/native/world_host_dev', import.meta.url).pathname,
});
const browser = await launchBrowser();
await mkdir('reports/local/w1-debug', { recursive: true });
try {
  const observed = await observedPage(browser, host.url);
  const page = observed.page;
  page.on('console', (message) => console.log('browser-console', message.type(), message.text()));
  const debuggerSession = await page.context().newCDPSession(page);
  debuggerSession.on('Debugger.scriptParsed', async (script) => {
    if (script.scriptLanguage !== 'WebAssembly' && !script.url.startsWith('wasm:')) return;
    console.log('wasm-script', JSON.stringify(script));
    for (const columnNumber of Object.values(runtimeLayout.debugger))
      console.log(
        'breakpoint',
        await debuggerSession
          .send('Debugger.setBreakpoint', {
            location: { scriptId: script.scriptId, lineNumber: 0, columnNumber },
          })
          .catch((e) => ({ error: e.message })),
      );
  });
  debuggerSession.on('Debugger.paused', async (event) => {
    console.log(
      'exception',
      JSON.stringify({
        reason: event.reason,
        data: event.data,
        frames: event.callFrames
          .slice(0, 8)
          .map((frame) => ({ name: frame.functionName, url: frame.url, location: frame.location })),
      }),
    );
    if (event.reason === 'other') {
      for (const scope of event.callFrames[0].scopeChain) {
        if (scope.type === 'local') {
          const properties = await debuggerSession.send('Runtime.getProperties', {
            objectId: scope.object.objectId,
            ownProperties: true,
          });
          const values = {};
          for (const property of properties.result.filter((p) => /^\$var\d+$/.test(p.name) && p.value?.objectId)) {
            const detail = await debuggerSession.send('Runtime.getProperties', {
              objectId: property.value.objectId,
              ownProperties: true,
            });
            values[property.name] = detail.result.map((v) => ({ name: v.name, value: v.value }));
          }
          const numbers = Object.fromEntries(
            Object.entries(values).map(([k, v]) => [
              k,
              v.find((p) => p.name === 'value')?.value?.value,
            ]),
          );
          console.log('local-values', JSON.stringify(numbers));
          if (event.callFrames[0].location.columnNumber === runtimeLayout.debugger.worldReaderQueue && numbers.$var9 > 200) {
            console.log(
              'world-reader-memory',
              JSON.stringify(
                await debuggerSession.send('Runtime.evaluate', {
                  expression: `JSON.stringify({at:performance.now(),maxTick:Module.HEAPU32[(${runtimeLayout.globals.world}+${runtimeLayout.world.maxTick})>>>2],latestTick:Module.HEAPU32[(${runtimeLayout.globals.world}+${runtimeLayout.world.latestTick})>>>2],requestAck:Module.HEAPU32[(${runtimeLayout.globals.world}+${runtimeLayout.world.requestAck})>>>2]})`,
                  returnByValue: true,
                }),
              ),
            );
          }
        }
      }
    }
    await debuggerSession.send('Debugger.resume');
  });
  await debuggerSession.send('Debugger.enable');
  await debuggerSession.send('Debugger.setPauseOnExceptions', { state: 'all' });
  await page.evaluate(layout => {
    window.__gateDraw = {};
    const original = CanvasRenderingContext2D.prototype.fillText;
    CanvasRenderingContext2D.prototype.fillText = function (text, ...args) {
      const u32 = (a) => Module.HEAPU32[a >>> 2],
        root = layout.globals.world;
      const ptr = u32(root + layout.world.views),
        gate = ptr ? u32(ptr) : 0;
      window.__gateDraw[String(text)] = {
        at: performance.now(),
        active: Module.HEAPU8[layout.globals.active],
        count: u32(root + layout.world.viewCount),
        gate,
        flags: gate ? Module.HEAPU8[gate + layout.view.flags] : null,
        profile: Module.HEAPU8[layout.globals.profileReady],
        ready: Module.HEAPU8[layout.globals.connected],
        uiAlpha: layout.loadingUi.alpha.map((a) => Module.HEAPF32[a >>> 2]),
      };
      return original.call(this, text, ...args);
    };
    const draw = CanvasRenderingContext2D.prototype.drawImage;
    CanvasRenderingContext2D.prototype.drawImage = function (...args) {
      if (this.canvas.id === 'canvas') {
        const u32 = (a) => Module.HEAPU32[a >>> 2],
          ptr = u32(layout.globals.world + layout.world.views),
          gate = ptr ? u32(ptr) : 0;
        window.__lastCanvasDraw = {
          at: performance.now(),
          gate,
          flags: gate ? Module.HEAPU8[gate + layout.view.flags] : null,
          alpha: this.globalAlpha,
        };
      }
      return draw.apply(this, args);
    };
  }, runtimeLayout);
  await page.waitForTimeout(700);
  await page.screenshot({ path: 'reports/local/w1-debug/before.png' });
  console.log('labels-before', (await readRuntime(page)).observer.labels);
  await page.mouse.click(640, 397);
  await page.waitForTimeout(4000);
  console.log(
    'project-result',
    await (await fetch(host.url + 'world/test/projection?step=delta', { method: 'POST' })).text(),
  );
  await page.waitForTimeout(500);
  await page.screenshot({ path: 'reports/local/w1-debug/after.png' });
  const state = await readRuntime(page);
  const world = await page.evaluate(layout => {
    const root = layout.globals.world,
      u32 = (address) => Module.HEAPU32[address >>> 2];
    const chunk = u32(root + layout.world.entityChunks),
      entity = chunk ? chunk + layout.entity.bytes : 0;
    const transform = entity ? u32(entity + layout.entity.transform) : 0;
    const gate = u32(root + layout.world.views) ? u32(u32(root + layout.world.views)) : 0;
    return {
      active: Module.HEAPU8[layout.globals.active],
      root,
      gateCount: u32(root + layout.world.viewCount),
      gatePointer: u32(root + layout.world.views),
      uiGateBytes: [layout.globals.connected, layout.globals.profileInitialized,
        layout.globals.profileRequested, layout.globals.profileReady,
        layout.globals.hasPasskey, layout.globals.passkeySkipped].map(
        (a) => [a, Module.HEAPU8[a]],
      ),
      uiGateWords: [layout.globals.displayedLevel, layout.globals.selectedLoadout].map((a) => [a, u32(a)]),
      gateFlags: gate ? Module.HEAPU8[gate + layout.view.flags] : null,
      gateWords: gate ? Array.from(Module.HEAPU32.subarray(gate >>> 2, (gate + 80) >>> 2)) : [],
      gateFirst: gate,
      profile: [layout.globals.connected, layout.globals.profileInitialized,
        layout.globals.profileRequested, layout.globals.profileReady].map((a) => Module.HEAPU8[a]),
      tick: u32(root + layout.world.maxTick),
      latestTick: u32(root + layout.world.latestTick),
      ack: u32(root + layout.world.requestAck),
      chunk,
      entity,
      handle: entity ? u32(entity + layout.entity.handle) : 0,
      transform,
      x: transform ? Module.HEAPF32[(transform + layout.transform.x) >>> 2] : null,
      y: transform ? Module.HEAPF32[(transform + layout.transform.y) >>> 2] : null,
    };
  }, runtimeLayout);
  console.log('labels-after', state.observer.labels);
  console.log('world', world);
  console.log(
    'draw',
    JSON.stringify(
      await page.evaluate(layout => ({
        now: performance.now(),
        draw: window.__gateDraw,
        last: window.__lastCanvasDraw,
        uiAlpha: [...layout.loadingUi.alpha, layout.loadingUi.connectingAuxiliary].map((a) => Module.HEAPF32[a >>> 2]),
      }), runtimeLayout),
      null,
      2,
    ),
  );
  console.log('native', await (await fetch(host.url + 'world/test/state')).text());
  await writeFile(
    'reports/local/w1-debug/report.json',
    JSON.stringify(
      {
        state,
        world,
        external: observed.external,
        errors: observed.errors,
        requests: observed.requests,
        network: await page.evaluate(() => window.__worldNetworkLog),
      },
      null,
      2,
    ),
  );
} finally {
  await browser.close();
  await host.close();
}
