import assert from 'node:assert/strict';
import path from 'node:path';
import { mkdir, mkdtemp, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { startWorldHost } from './serve.mjs';
import { launchBrowser, observedPage, readRuntime } from './browser.mjs';
import { waitWorld } from './world-observation.mjs';
import { readCombatScene } from './w2-observation.mjs';
import { runtimeLayout } from './runtime-layout.mjs';

// Original-consumer probe: ordinary guest/Ready clicks and socket records only.
// The addresses below are observations of the frozen build, never write targets.
async function entities(page) {
  return (await readCombatScene(page)).entities;
}

const output = path.resolve(process.env.WORLD_PROBE_OUTPUT || 'reports/local/w2-projection');
await mkdir(output, { recursive: true });
const temporary = await mkdtemp(path.join(tmpdir(), 'world-projection-'));
const host = await startWorldHost({
  nativeBinary: path.resolve('build/world/native/world_host_dev'),
  database: path.join(temporary, 'guest.sqlite'),
});
const browser = await launchBrowser();
let observed;
try {
  observed = await observedPage(browser, host.url);
  const { page } = observed;
  if (process.env.WORLD_PROBE_DEBUG) {
    const debuggerSession = await page.context().newCDPSession(page);
    await debuggerSession.send('Debugger.enable');
    debuggerSession.on('Debugger.paused', async (event) => {
      console.log('original-paused', JSON.stringify({ reason: event.reason, frames: event.callFrames.slice(0, 10).map((f) => ({ function: f.functionName, location: f.location })) }));
      for (const scope of event.callFrames[0].scopeChain.filter((s) => s.type === 'local')) {
        const properties = await debuggerSession.send('Runtime.getProperties', { objectId: scope.object.objectId, ownProperties: true });
        const values = {};
        for (const property of properties.result.filter((p) => /^\$var(?:0|1|2|4|5|6|7|8|9|10)$/.test(p.name))) {
          if (property.value?.objectId) {
            const detail = await debuggerSession.send('Runtime.getProperties', { objectId: property.value.objectId, ownProperties: true });
            values[property.name] = detail.result.map((v) => ({ name: v.name, value: v.value }));
          } else values[property.name] = property.value;
        }
        console.log('original-locals', JSON.stringify(values));
        const number = (name) => values[name]?.find((v) => v.name === 'value')?.value?.value;
        const state = number('$var0'), entity = number('$var1');
        if (state && entity) {
          console.log('original-component', JSON.stringify(await debuggerSession.send('Runtime.evaluate', {
            expression: `JSON.stringify({rendererType:Module.HEAPU8[${state}+4],handle:Module.HEAPU32[(${entity}+${runtimeLayout.entity.handle})>>>2],world:Module.HEAPU32[${entity}>>>2],mob:Module.HEAPU32[(${entity}+${runtimeLayout.entity.mob})>>>2]})`, returnByValue: true,
          })));
        }
      }
      await debuggerSession.send('Debugger.resume');
    });
    setTimeout(() => debuggerSession.send('Debugger.pause').catch(() => {}), 10000).unref();
  }
  await page.waitForTimeout(800);
  if (!(await page.evaluate(() => window.__worldProbe.events.some((e) => e.event === 'socket-create' && e.url.endsWith('/world/socket/world-map-0'))))) {
    await page.mouse.click(640, 397);
  }
  const readyDeadline = Date.now() + 10000;
  while (!(await page.evaluate(() => {
    const at = window.__worldProbe.labelLastSeen.Ready;
    return at && performance.now() - at < 500;
  }))) {
    if (Date.now() > readyDeadline) throw new Error('Original Ready label missing');
    await page.waitForTimeout(50);
  }
  console.log('original-ready');
  for (let i = 0; i < 5; ++i) {
    await page.mouse.click(709, 464);
    try {
      await waitWorld(page, (w) => w.handle === 32769 && w.viewFlags === 0, 'Ready', 1200);
      break;
    } catch (error) {
      if (i === 4) throw error;
    }
  }
  console.log('original-spawned');
  const manual = await fetch(host.url + 'world/test/clock?mode=manual', { method: 'POST' });
  assert.equal(manual.status, 200);
  const fixture = await fetch(host.url + 'world/test/fixture?name=default', { method: 'POST' });
  assert.equal(fixture.status, 200);
  await fetch(host.url + 'world/test/clock?mode=step&steps=3', { method: 'POST' });
  let snapshot;
  const deadline = Date.now() + 8000;
  do {
    snapshot = await entities(page);
    if (snapshot.some((e) => e.petal?.renderer) && snapshot.some((e) => e.mob?.renderer) && snapshot.some((e) => e.drop?.renderer)) break;
    await page.waitForTimeout(100);
  } while (Date.now() < deadline);
  await fetch(host.url + 'world/test/clock?mode=realtime', { method: 'POST' });
  await page.waitForTimeout(2200);
  await fetch(host.url + 'world/test/clock?mode=manual', { method: 'POST' });
  const native = await (await fetch(host.url + 'world/test/state')).json();
  const runtime = await readRuntime(page);
  await page.screenshot({ path: path.join(output, 'original-combat.png') });
  const report = { browser: browser.version(), entities: snapshot, native, runtime, errors: observed.errors, external: observed.external };
  await writeFile(path.join(output, 'report.json'), JSON.stringify(report, null, 2));
  assert.ok(snapshot.some((e) => e.petal?.renderer), 'Original petal factory did not run');
  assert.ok(snapshot.some((e) => e.mob?.renderer), 'Original mob factory did not run');
  assert.ok(snapshot.some((e) => e.drop?.renderer), 'Original loot draw pass did not run');
  for (const entity of snapshot.filter((e) => e.petal || e.mob || e.drop)) {
    assert.equal(entity.player, 0, 'A nonplayer installed player flower component 1');
    assert.ok(entity.style, 'Missing original renderer style');
  }
  assert.deepEqual(observed.errors, []);
  assert.deepEqual(runtime.observer.events.filter((e) => ['error', 'rejection'].includes(e.event)), []);
  await page.evaluate(() => {
    const original = CanvasRenderingContext2D.prototype.fillText;
    CanvasRenderingContext2D.prototype.fillText = function (text, x, y, ...rest) {
      if (String(text) === 'Continue' && this.canvas.id === 'canvas') {
        const matrix = this.getTransform(), width = this.measureText(String(text)).width;
        const center = this.textAlign === 'center' ? x : (this.textAlign === 'right' || this.textAlign === 'end' ? x - width / 2 : x + width / 2);
        const point = new DOMPoint(center, y - 5).matrixTransform(matrix);
        const rect = this.canvas.getBoundingClientRect();
        window.__continueDraw = { x: rect.x + point.x * rect.width / this.canvas.width, y: rect.y + point.y * rect.height / this.canvas.height, at: performance.now() };
      }
      return original.call(this, text, x, y, ...rest);
    };
  });
  await fetch(host.url + 'world/test/kill', { method: 'POST' });
  await fetch(host.url + 'world/test/clock?mode=step&steps=6', { method: 'POST' });
  let continueDraw;
  const deathDeadline = Date.now() + 8000;
  do {
    continueDraw = await page.evaluate(() => window.__continueDraw);
    if (continueDraw) break;
    await page.waitForTimeout(50);
  } while (Date.now() < deathDeadline);
  await page.waitForTimeout(1000);
  continueDraw = await page.evaluate(() => window.__continueDraw);
  await page.screenshot({ path: path.join(output, 'original-death.png') });
  assert.ok(continueDraw, 'Original Continue label did not draw');
  console.log('original-continue', JSON.stringify(continueDraw));
  await page.mouse.click(continueDraw.x, continueDraw.y);
  await page.waitForTimeout(300);
  await fetch(host.url + 'world/test/clock?mode=step&steps=6', { method: 'POST' });
  await page.waitForTimeout(300);
  const afterContinue = await (await fetch(host.url + 'world/test/state')).json();
  await writeFile(path.join(output, 'continue.json'), JSON.stringify({ continueDraw, before: native, after: afterContinue, scene: await readCombatScene(page), runtime: await readRuntime(page) }, null, 2));
  console.log(JSON.stringify({ result: 'pass', output, counts: { petal: snapshot.filter((e) => e.petal).length, mob: snapshot.filter((e) => e.mob).length, drop: snapshot.filter((e) => e.drop).length } }));
} finally {
  await browser.close();
  await host.close();
  await rm(temporary, { recursive: true, force: true });
}
