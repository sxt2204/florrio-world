import { startWorldHost } from './serve.mjs';
import { launchBrowser, observedPage, readRuntime } from './browser.mjs';
import { mkdir, writeFile } from 'node:fs/promises';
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
    for (const columnNumber of [0xf05a7, 0xfd1e2, 0xfd1f4, 0xff782])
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
          for (const property of properties.result.filter((p) =>
            [
              '$var1',
              '$var2',
              '$var3',
              '$var5',
              '$var7',
              '$var9',
              '$var10',
              '$var21',
              '$var25',
              '$var30',
            ].includes(p.name),
          )) {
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
          if (event.callFrames[0].location.columnNumber === 0xf05a7 && numbers.$var9 > 200) {
            console.log(
              'queue-memory',
              JSON.stringify(
                await debuggerSession.send('Runtime.evaluate', {
                  expression: `JSON.stringify({at:performance.now(),bytes:Array.from(Module.HEAPU8.slice(${numbers.$var7},${numbers.$var7 + 40})),queue:Array.from(Module.HEAPU32.slice((5277400+1824)>>>2,(5277400+1856)>>>2))})`,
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
  await page.evaluate(() => {
    window.__gateDraw = {};
    const original = CanvasRenderingContext2D.prototype.fillText;
    CanvasRenderingContext2D.prototype.fillText = function (text, ...args) {
      const u32 = (a) => Module.HEAPU32[a >>> 2],
        root = 5277400;
      const ptr = u32(root + 1112),
        gate = ptr ? u32(ptr) : 0;
      window.__gateDraw[String(text)] = {
        at: performance.now(),
        active: Module.HEAPU8[5277392],
        count: u32(root + 1104),
        gate,
        flags: gate ? Module.HEAPU8[gate + 44] : null,
        profile: Module.HEAPU8[5441058],
        ready: Module.HEAPU8[5441048],
        uiAlpha: [5104604, 5104680, 5104752, 5104824].map((a) => Module.HEAPF32[a >>> 2]),
      };
      return original.call(this, text, ...args);
    };
    const draw = CanvasRenderingContext2D.prototype.drawImage;
    CanvasRenderingContext2D.prototype.drawImage = function (...args) {
      if (this.canvas.id === 'canvas') {
        const u32 = (a) => Module.HEAPU32[a >>> 2],
          ptr = u32(5278512),
          gate = ptr ? u32(ptr) : 0;
        window.__lastCanvasDraw = {
          at: performance.now(),
          gate,
          flags: gate ? Module.HEAPU8[gate + 44] : null,
          alpha: this.globalAlpha,
        };
      }
      return draw.apply(this, args);
    };
  });
  await page.waitForTimeout(700);
  await page.screenshot({ path: 'reports/local/w1-debug/before.png' });
  console.log('labels-before', (await readRuntime(page)).observer.labels);
  await page.mouse.click(640, 415);
  await page.waitForTimeout(4000);
  console.log(
    'project-result',
    await (await fetch(host.url + 'world/test/projection?step=delta', { method: 'POST' })).text(),
  );
  await page.waitForTimeout(500);
  await page.screenshot({ path: 'reports/local/w1-debug/after.png' });
  const state = await readRuntime(page);
  const world = await page.evaluate(() => {
    const root = 5277400,
      u32 = (address) => Module.HEAPU32[address >>> 2];
    const chunk = u32(root + 1512),
      entity = chunk ? chunk + 408 : 0;
    const transform = entity ? u32(entity + 72) : 0;
    const gate = u32(root + 1112) ? u32(u32(root + 1112)) : 0;
    return {
      active: Module.HEAPU8[5277392],
      root,
      gateCount: u32(root + 1104),
      gatePointer: u32(root + 1112),
      uiGateBytes: [5429224, 5429216, 5298052, 5297993, 5429275, 5440865, 5440866, 5476968].map(
        (a) => [a, Module.HEAPU8[a]],
      ),
      uiGateWords: [5429268, 5440888].map((a) => [a, u32(a)]),
      gateFlags: gate ? Module.HEAPU8[gate + 44] : null,
      gateWords: gate ? Array.from(Module.HEAPU32.subarray(gate >>> 2, (gate + 80) >>> 2)) : [],
      gateFirst: u32(root + 1112) ? u32(u32(root + 1112)) : 0,
      profile: [5441048, 5441056, 5441057, 5441058].map((a) => Module.HEAPU8[a]),
      tick: u32(root + 1352),
      latestTick: u32(root + 1356),
      ack: u32(root + 1436),
      chunk,
      entity,
      handle: entity ? u32(entity + 28) : 0,
      transform,
      x: transform ? Module.HEAPF32[(transform + 24) >>> 2] : null,
      y: transform ? Module.HEAPF32[(transform + 28) >>> 2] : null,
    };
  });
  console.log('labels-after', state.observer.labels);
  console.log('world', world);
  console.log(
    'draw',
    JSON.stringify(
      await page.evaluate(() => ({
        now: performance.now(),
        draw: window.__gateDraw,
        last: window.__lastCanvasDraw,
        uiAlpha: [5104604, 5104680, 5104684, 5104752, 5104824].map((a) => Module.HEAPF32[a >>> 2]),
      })),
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
