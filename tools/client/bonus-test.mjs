import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdir, mkdtemp, rm, writeFile } from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { launchBrowser, observedPage } from './browser.mjs';
import { startWorldHost } from './serve.mjs';
import { readNativeUi, skipNativePasskey } from './native-ui.mjs';

// Only the isolated database fixture is seeded. Controls, network requests and
// all Bonus pixels belong to the original client.
const temporary = await mkdtemp(path.join(os.tmpdir(), 'world-bonus-browser-'));
const database = path.join(temporary, 'guests.sqlite');
const output = path.resolve(process.env.WORLD_BONUS_OUTPUT || 'reports/local/bonus');
await mkdir(output, { recursive: true });
const sql = (query, parameters = []) => JSON.parse(execFileSync('python3', ['-c',
  'import sqlite3,json,sys\n' +
  'with sqlite3.connect(sys.argv[1]) as db:\n' +
  ' print(json.dumps(db.execute(sys.argv[2],json.loads(sys.argv[3])).fetchall()))',
  database, query, JSON.stringify(parameters)], { encoding: 'utf8' }));
const host = await startWorldHost({
  nativeBinary: path.resolve('build/world/native/world_host_dev'), database,
});
const browser = await launchBrowser();
let observed;
try {
  observed = await observedPage(browser, host.url);
  const { page } = observed;
  const until = async (read, predicate, description) => {
    const deadline = Date.now() + 18000;
    let last;
    while (Date.now() < deadline) {
      last = await read();
      if (predicate(last)) return last;
      await page.waitForTimeout(75);
    }
    throw new Error(`Timed out: ${description}: ${JSON.stringify(last)}`);
  };
  const label = async text => {
    let previous, stableSince;
    return until(async () => (await readNativeUi(page)).find(value => value.text === text),
      value => {
        if (!value || !previous ||
            Math.hypot(value.x - previous.x, value.y - previous.y) > .25) {
          stableSince = Date.now();
        }
        previous = value;
        return value && Date.now() - stableSince >= 150;
      }, text);
  };
  const clickAt = async (x, y) => {
    await page.mouse.move(x, y);
    await page.evaluate(() => new Promise(resolve =>
      requestAnimationFrame(() => requestAnimationFrame(resolve))));
    await page.mouse.click(x, y, { delay: 80 });
  };
  const click = async text => {
    const value = await label(text);
    await clickAt(value.x, value.y);
  };
  const native = () => page.evaluate(() => ({
    auto: Module.HEAPU8[6244116],
    present: Module.HEAPU8[5661264],
    timestamp: Module.HEAPF64[5661256 / 8],
    streak: Module.HEAPU32[5661280 / 4],
  }));
  const title = async () => {
    await click('Play as guest');
    await skipNativePasskey(page);
    await label('Ready');
  };
  const enter = async () => {
    await title();
    for (let attempt = 0; attempt < 5; ++attempt) {
      await click('Ready');
      await page.waitForTimeout(400);
      const state = await (await fetch(host.url + 'world/test/state')).json();
      if (state.connections.some(c => c.session?.playing && c.session.life)) return;
    }
    throw new Error('Original Ready did not spawn a flower');
  };
  const openBonus = async () => {
    // The native Shop entry is the star icon in the 1280x900 world view.
    await clickAt(164, 27);
    await click('Bonus');
    await label('Earn bonus drops');
  };
  await title();
  const account = await page.evaluate(() => localStorage.cp6_player_id);
  assert.equal((await native()).auto, 1, 'Native default auto activation is enabled');
  sql('INSERT INTO player_settings(account,auto_activate_bonus) VALUES(?,0) ' +
    'ON CONFLICT(account) DO UPDATE SET auto_activate_bonus=0', [account]);
  await page.reload();
  await enter();
  assert.equal((await native()).auto, 0, 'Saved auto-off restored in the native setting');
  await openBonus();
  await until(() => readNativeUi(page),
    labels => labels.some(l => l.text.startsWith('You can activate your bonus now.')),
    'original available Bonus text');
  await page.screenshot({ path: path.join(output, 'available.png') });
  await click('Activate');
  const row = () => sql('SELECT activated_at,streak FROM account_bonus WHERE account=?', [account])[0];
  await until(row, value => value?.[1] === 1, 'manual activation from the original button');
  const first = row();
  await until(native, value => value.present === 1 && value.streak === 1,
    'authoritative native activation state');
  await until(() => readNativeUi(page),
    labels => labels.some(l => l.text.startsWith('Your bonus is active for')),
    'original active countdown');
  await page.screenshot({ path: path.join(output, 'active.png') });
  await page.reload();
  await enter();
  await openBonus();
  assert.deepEqual(row(), first, 'Reload retained the activation timestamp and streak');
  assert.equal((await native()).auto, 0);
  const automatic = await label('Activate automatically');
  await clickAt(33, automatic.y);
  await until(() => sql('SELECT auto_activate_bonus FROM player_settings WHERE account=?', [account]),
    rows => rows[0]?.[0] === 1, 'native checkbox persisted');
  const makeAvailable = streak => {
    sql('UPDATE account_bonus SET activated_at=?,streak=? WHERE account=?',
      [Date.now() / 1000 - 82801, streak, account]);
    sql('UPDATE profiles SET version=version+1 WHERE account=?', [account]);
  };
  makeAvailable(6);
  await until(row, value => value?.[1] === 7 && value[0] > Date.now() / 1000 - 60,
    'native auto activation of seventh 3x Bonus');
  await until(native, value => value.streak === 7, 'native seventh activation profile');
  await page.screenshot({ path: path.join(output, 'seventh.png') });
  makeAvailable(7);
  await until(row, value => value?.[1] === 1 && value[0] > Date.now() / 1000 - 60,
    'native automatic next cycle');
  await page.reload();
  await enter();
  assert.equal((await native()).auto, 1, 'Saved auto-on restored');
  assert.equal(row()[1], 1);
  const state = await (await fetch(host.url + 'world/test/state')).json();
  assert.ok(state.connections.filter(c => c.session?.identified)
    .every(c => c.session.unsupportedTypes === 0), 'Bonus requests reached the supported parser');
  assert.deepEqual(observed.errors, []);
  await writeFile(path.join(output, 'report.json'), JSON.stringify({
    passed: true, manualActivation: true, autoActivation: true, seventhBonus: true,
    nextCycle: true, refreshPersistence: true, native: await native(), errors: observed.errors,
  }, null, 2) + '\n');
  console.log('Original Bonus UI: manual/auto activation, seventh Bonus and refresh passed');
} catch (error) {
  if (observed?.page) {
    await observed.page.screenshot({ path: path.join(output, 'failure.png') });
    await writeFile(path.join(output, 'failure.json'), JSON.stringify({
      labels: await readNativeUi(observed.page),
      errors: observed.errors,
    }, null, 2) + '\n');
  }
  throw error;
} finally {
  await browser.close();
  await host.close();
  await rm(temporary, { recursive: true, force: true });
}
