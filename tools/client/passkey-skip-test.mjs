import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdir, mkdtemp, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { launchBrowser, observedPage } from './browser.mjs';
import { observeNativeUi, readNativeUi, skipNativePasskey } from './native-ui.mjs';
import { runtimeLayout } from './runtime-layout.mjs';
import { startWorldHost } from './serve.mjs';

const output = path.resolve(process.env.WORLD_PASSKEY_SKIP_OUTPUT || 'reports/local/passkey-skip');
await mkdir(output, { recursive: true });
const temporary = await mkdtemp(path.join(tmpdir(), 'world-passkey-skip-'));
const database = path.join(temporary, 'guests.sqlite');
let host, browser, observed;
const until = async (read, predicate, description) => {
  const deadline = Date.now() + 15000;
  let value;
  do {
    value = await read();
    if (predicate(value)) return value;
    await new Promise(resolve => setTimeout(resolve, 50));
  } while (Date.now() < deadline);
  throw new Error(`${description}: ${JSON.stringify(value)}`);
};
try {
  host = await startWorldHost({ nativeBinary: path.resolve('build/world/native/world_host_dev'), database });
  browser = await launchBrowser();
  observed = await observedPage(browser, host.url);
  const { page } = observed;
  await observeNativeUi(page);
  const guest = () => page.evaluate(() =>
    performance.now() - (window.__worldProbe.labelLastSeen['Play as guest'] ?? -Infinity) < 500);
  await until(guest, Boolean, 'native guest button');
  await page.mouse.click(640, 397);
  await skipNativePasskey(page);
  const token = await page.evaluate(() => localStorage.cp6_player_id);
  assert.match(token, /^[0-9a-f]{64}$/);
  execFileSync('python3', ['-c',
    'import sqlite3,sys\n' +
    'with sqlite3.connect(sys.argv[1]) as db:\n' +
    ' db.execute("UPDATE profiles SET experience=1000000000000,name=?,version=version+1 WHERE account=?",("Passkey_Test",sys.argv[2]))',
    database, token]);
  await page.reload();
  await until(guest, Boolean, 'guest button after high-level profile reload');
  await page.mouse.click(640, 397);
  const countdownLabels = await until(() => readNativeUi(page), labels =>
    labels.some(label => /^Skip \(\d+\)$/.test(label.text)), 'original Passkey countdown');
  await page.screenshot({ path: path.join(output, 'countdown.png') });
  const result = await skipNativePasskey(page);
  assert.equal(result.skipped, true, 'original Skip button clicked');
  assert.ok(result.countdown.length > 0, 'observed the original disabled countdown');
  assert.ok(result.elapsedMs >= 8500, 'native countdown completed before Skip was clicked');
  const flags = await page.evaluate(layout => ({
    level: Module.HEAP32[layout.globals.displayedLevel >>> 2],
    hasPasskey: Module.HEAPU8[layout.globals.hasPasskey],
    skipped: Module.HEAPU8[layout.globals.passkeySkipped],
  }), runtimeLayout);
  assert.ok(flags.level >= 50);
  assert.equal(flags.hasPasskey, 0, 'guest remains without a Passkey');
  assert.equal(flags.skipped, 1, 'the native UI committed its local Skip state');
  assert.deepEqual(observed.errors, []);
  assert.deepEqual(observed.external, []);
  await page.screenshot({ path: path.join(output, 'skipped-title.png') });
  const report = {
    result: 'pass', buildHash: runtimeLayout.buildHash,
    originalCanvasOnly: true, countdownLabels, skip: result, flags,
    title: await readNativeUi(page), errors: observed.errors, external: observed.external,
  };
  await writeFile(path.join(output, 'report.json'), JSON.stringify(report, null, 2) + '\n');
  console.log(JSON.stringify({ result: 'pass', output, skip: result, flags }));
} catch (error) {
  await observed?.page.screenshot({ path: path.join(output, 'failure.png') }).catch(() => {});
  await writeFile(path.join(output, 'failure.json'), JSON.stringify({
    error: String(error), labels: observed ? await readNativeUi(observed.page) : null,
    errors: observed?.errors, nativeLog: host?.nativeLog,
  }, null, 2) + '\n');
  throw error;
} finally {
  await observed?.context.close();
  await browser?.close();
  await host?.close();
  await rm(temporary, { recursive: true, force: true });
}
