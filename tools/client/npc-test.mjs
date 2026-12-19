import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { launchBrowser, observedPage } from './browser.mjs';
import { startWorldHost } from './serve.mjs';
import { readNativeUi, skipNativePasskey } from './native-ui.mjs';

const temporary = await mkdtemp(path.join(os.tmpdir(), 'world-npc-browser-'));
const database = path.join(temporary, 'guests.sqlite');
const output = path.resolve(process.env.WORLD_NPC_OUTPUT || 'reports/local/npc');
await mkdir(output, { recursive: true });
const sql = (query, parameters = []) => JSON.parse(execFileSync('python3', [
  '-c', 'import sqlite3,json,sys\n' +
    'with sqlite3.connect(sys.argv[1]) as db:\n' +
    ' rows=db.execute(sys.argv[2],json.loads(sys.argv[3])).fetchall()\n' +
    ' print(json.dumps(rows))', database, query, JSON.stringify(parameters),
], { encoding: 'utf8' }));
const host = await startWorldHost({
  nativeBinary: path.resolve('build/world/native/world_host_dev'), database,
});
let browser, observed, group, token;
const stages = [];
const state = async () => (await fetch(host.url + 'world/test/state')).json();
const current = async () => (await state()).connections.map(value => value.session)
  .find(value => value?.group === group && value.currentController);
const until = async (read, predicate, description, timeout = 20000) => {
  const deadline = Date.now() + timeout;
  let value;
  do {
    value = await read();
    if (predicate(value)) return value;
    await new Promise(resolve => setTimeout(resolve, 80));
  } while (Date.now() < deadline);
  throw new Error(`${description}: ${JSON.stringify(value).slice(0, 3000)}`);
};
const post = async route => {
  const response = await fetch(host.url + 'world/test/' + route, { method: 'POST' });
  assert.equal(response.status, 200);
  const value = await response.json();
  assert.ok(!value.error, JSON.stringify(value));
  return value;
};
const labels = () => readNativeUi(observed.page);
const clickLabel = async (text, predicate = () => true, recenter = false) => {
  const matches = value => value.text === text && predicate(value);
  const values = await until(labels, values => values.some(matches),
    `Original ${text} control`);
  const value = values.find(matches);
  await observed.page.mouse.move(value.x, value.y);
  await observed.page.evaluate(() => new Promise(resolve =>
    requestAnimationFrame(() => requestAnimationFrame(resolve))));
  await observed.page.mouse.click(value.x, value.y, { delay: 80 });
  if (recenter) {
    await observed.page.evaluate(() => new Promise(resolve =>
      requestAnimationFrame(() => requestAnimationFrame(resolve))));
    await observed.page.mouse.move(640, 450);
  }
};
const count = (type, rarity) => sql(
  'SELECT count FROM inventory WHERE account=? AND type=? AND rarity=?', [token, type, rarity],
)[0]?.[0] ?? 0;
const inventory = () => sql('SELECT type,rarity,count FROM inventory WHERE account=? ORDER BY type,rarity', [token]);
const selectRock = () => clickLabel('Rock', value => value.y > 800 && value.x < 150, true);
const command = text => clickLabel(text,
  value => value.x > 390 && value.x < 500 && value.y < 750, true);
const enter = async () => {
  await clickLabel('Play as guest');
  await skipNativePasskey(observed.page);
  for (let attempt = 0; attempt < 5; ++attempt) {
    await clickLabel('Ready', () => true, false);
    await observed.page.waitForTimeout(400);
    const sessions = (await state()).connections.map(value => value.session);
    const running = sessions.find(value => value?.playing && value.life && value.currentController);
    if (running) {
      group = running.group;
      return;
    }
  }
  throw new Error('Ready did not create a native player');
};
const stop = async () => {
  await observed.page.mouse.move(639, 450);
  await observed.page.mouse.move(640, 450);
  await observed.page.waitForTimeout(300);
};
const capture = async name => {
  await observed.page.waitForTimeout(600);
  const value = { name, session: await current(), labels: await labels() };
  stages.push(value);
  await observed.page.screenshot({ path: path.join(output, `${name}.png`) });
  console.log(JSON.stringify({ stage: name, labels: value.labels.map(value => value.text) }));
  return value;
};
const transfer = async map => {
  await post('clock?mode=realtime');
  const operation = `npc-${map}-${stages.length}`;
  const result = await post(`transfer?group=${group}&map=${map}&operation=${operation}`);
  assert.ok(['active', 'completed'].includes(result.status), JSON.stringify(result));
  await until(state, value => value.transfers.some(value =>
    value.operation === operation && value.status === 'completed'), `Confirmed ${map} baseline`);
  await stop();
};
const approach = async (map, object, title) => {
  await transfer(map);
  await post('clock?mode=manual');
  await until(async () => {
    const value = await post(`fixture?name=npc&group=${group}&object=${object}`);
    return value.queued;
  }, Boolean, `Natural ${title} entity`);
  await post('clock?mode=step&steps=2');
  await stop();
  await observed.page.keyboard.press('c');
  await until(labels, values => values.some(value => value.text === title), `Native ${title} menu`);
  return capture(title.toLowerCase());
};

try {
  browser = await launchBrowser();
  observed = await observedPage(browser, host.url);
  await enter();
  token = await observed.page.evaluate(() => localStorage.cp6_player_id);
  sql('DELETE FROM equipment WHERE account=?', [token]);
  sql('DELETE FROM inventory WHERE account=?', [token]);
  for (const rarity of [0, 1, 7]) {
    sql('INSERT INTO inventory(account,type,rarity,count) VALUES(?,3,?,40)', [token, rarity]);
  }
  sql("UPDATE profiles SET experience=1000000000000,name='NpcTester',version=version+1 WHERE account=?",
    [token]);
  await observed.page.reload();
  await enter();
  await stop();
  await approach('desert', 62, 'Trade');
  await selectRock();
  await command('Trade');
  await until(() => count(74, 0), value => value === 1, 'Native Trade commits one Coin');
  assert.equal(count(3, 0), 39);
  assert.equal(sql("SELECT count(*) FROM sqlite_master WHERE type='table' AND " +
    "name IN ('economy_operations','npc_operation_results')")[0][0], 0);
  await capture('trade-result');
  await observed.page.waitForTimeout(300);
  assert.equal(count(74, 0), 1, 'Trade cooldown prevents another exchange');
  assert.ok(sql('SELECT trade_ready_at FROM npc_accounts WHERE account=?', [token])[0][0] >
    Date.now() / 1000 + 86000);
  await observed.page.keyboard.press('c');
  await approach('ocean', 64, 'Oracle');
  await selectRock();
  await command('Craft');
  await until(() => count(3, 1), value => value === 41, 'Native Oracle guaranteed upgrade');
  assert.equal(count(3, 0), 32);
  await capture('oracle-result');
  await observed.page.waitForTimeout(300);
  assert.equal(count(3, 1), 41, 'Oracle cooldown prevents another exchange');
  assert.ok(sql('SELECT oracle_ready_at FROM npc_accounts WHERE account=?', [token])[0][0] >
    Date.now() / 1000 + 1600);
  await observed.page.keyboard.press('c');
  await approach('jungle', 66, 'Forge');
  await clickLabel('Rock', value => value.y > 800);
  await command('Forge');
  await until(async () => {
    await post('clock?mode=step&steps=2');
    return sql('SELECT owner,ready_at FROM forged_uniques WHERE type=3');
  },
    value => value[0]?.[0] === token, 'Native Forge creates a separately owned Unique');
  assert.equal(count(3, 7), 35);
  assert.equal(count(3, 9), 0, 'Forged Unique never enters admin inventory');
  await capture('forge-result');
  await observed.page.keyboard.press('c');
  const evidence = JSON.parse(await readFile('docs/protocol/npc-runtime-52618cae.json', 'utf8'));
  const recipes = evidence.samples.find(sample => sample.name === 'original-assembler-recipe-order').recipes;
  const types = [...new Set(recipes.flatMap(recipe => [...recipe.inputs, ...recipe.outputs])
    .map(item => item.type))];
  sql('INSERT INTO inventory(account,type,rarity,count) ' +
    'SELECT ?,types.value,rarities.value,200000 FROM json_each(?) AS types ' +
    "CROSS JOIN json_each('[0,1,2,3,4,5,6,7]') AS rarities " +
    'WHERE true ' +
    'ON CONFLICT(account,type,rarity) DO UPDATE SET count=excluded.count',
  [token, JSON.stringify(types)]);
  sql('UPDATE profiles SET version=version+1 WHERE account=?', [token]);
  await approach('factory', 75, 'Assemble');
  const before = new Map(inventory().map(([type, rarity, count]) => [`${type}:${rarity}`, count]));
  await command('Assemble');
  const changes = await until(() => inventory().map(([type, rarity, count]) =>
    [type, rarity, count - (before.get(`${type}:${rarity}`) ?? 0)]).filter(([, , delta]) => delta),
  rows => rows.length > 0, 'Native Assembler commits its offered recipe');
  const rarity = changes[0][1];
  assert.ok(changes.every(([, tier]) => tier === rarity));
  const recipe = recipes.find(candidate => {
    const delta = new Map();
    for (const item of candidate.inputs) delta.set(item.type, (delta.get(item.type) ?? 0) - item.count);
    for (const item of candidate.outputs) delta.set(item.type, (delta.get(item.type) ?? 0) + item.count);
    const repetitions = changes[0][2] / delta.get(changes[0][0]);
    return Number.isInteger(repetitions) && repetitions > 0 && delta.size === changes.length &&
      changes.every(([type, , change]) => delta.get(type) * repetitions === change);
  });
  assert.ok(recipe, `Inventory changes must match one recipe: ${JSON.stringify(changes)}`);
  await capture('assemble-result');
  const catalog = JSON.parse(await readFile('data/catalog/catalog.json', 'utf8'));
  const outputType = recipe.outputs[0].type;
  const outputName = outputType === 94 && rarity < 9 ? 'Fragment'
    : catalog.petals.find(item => item.id === outputType).name;
  await clickLabel(outputName, value =>
    value.x > 100 && value.x < 350 && value.y > 650 && value.y < 830, true);
  const previous = JSON.stringify(inventory());
  await command('Assemble');
  await until(inventory, value => JSON.stringify(value) !== previous,
    'Assembler allows repeated exchanges without cooldown');
  await observed.page.keyboard.press('c');
  sql('DELETE FROM inventory WHERE account=?', [token]);
  sql('INSERT INTO inventory(account,type,rarity,count) VALUES(?,3,0,10),(?,3,7,20)', [token, token]);
  sql('UPDATE profiles SET version=version+1 WHERE account=?', [token]);
  await approach('crystal_room', 84, 'Absorb');
  const previousXp = sql('SELECT experience FROM profiles WHERE account=?', [token])[0][0];
  await selectRock();
  await clickLabel('Absorb', value => value.x > 200 && value.x < 350 && value.y < 750, true);
  const remaining = await until(() => count(3, 0), value => value < 10,
    'Native Crystal consumes petals');
  const absorbed = 10 - remaining;
  assert.equal(count(3, 0), 10 - absorbed);
  assert.equal(sql('SELECT experience FROM profiles WHERE account=?', [token])[0][0],
    previousXp + absorbed);
  assert.equal(sql('SELECT crystal_debt FROM npc_accounts WHERE account=?', [token])[0][0],
    absorbed);
  await capture('absorb-result');
  await clickLabel('x20', value => value.y > 800 && value.x > 450, true);
  await clickLabel('Absorb', value => value.x > 200 && value.x < 350 && value.y < 750, true);
  await until(() => count(3, 7), value => value === 19,
    'Native Crystal absorbs a Super and spends visible energy');
  assert.equal(count(3, 7), 19);
  assert.equal(sql('SELECT experience FROM profiles WHERE account=?', [token])[0][0],
    previousXp + absorbed + 5_000_000_000);
  const debt = sql('SELECT crystal_debt FROM npc_accounts WHERE account=?', [token])[0][0];
  assert.ok(debt >= 5_000_000_000 && debt <= 5_000_000_000 + absorbed);
  await post('clock?mode=step&steps=2');
  await until(labels, values => values.some(value => value.text === '90%'),
    'Original Crystal energy falls to 90%');
  await capture('absorb-energy');
  assert.deepEqual(observed.errors, []);
  assert.deepEqual(observed.external, []);
  assert.ok((await state()).connections.every(value => !value.session?.unsupportedTypes));
  await writeFile(path.join(output, 'report.json'), JSON.stringify({
    passed: true, stages, pageErrors: observed.errors, externalRequests: observed.external,
  }, null, 2) + '\n');
  console.log(JSON.stringify({ passed: true, output }));
} catch (error) {
  if (observed) {
    await observed.page.screenshot({ path: path.join(output, 'failure.png') }).catch(() => {});
    await writeFile(path.join(output, 'failure.json'), JSON.stringify({
      error: error.stack, stages, nativeLog: host.nativeLog,
      state: await state().catch(error => ({ error: String(error) })),
      labels: await labels(), pageErrors: observed.errors,
    }, null, 2) + '\n');
  }
  throw error;
} finally {
  await browser?.close();
  await host.close();
  await rm(temporary, { recursive: true, force: true });
}
