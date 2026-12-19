import assert from 'node:assert/strict';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { mkdir, mkdtemp, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { startWorldHost } from './serve.mjs';
import { launchBrowser, observedPage } from './browser.mjs';
import { readNativeUi, skipNativePasskey } from './native-ui.mjs';

const output = path.resolve(process.env.WORLD_BAN_OUTPUT || 'reports/local/ban');
const temporary = await mkdtemp(path.join(tmpdir(), 'world-ban-browser-'));
const database = path.join(temporary, 'accounts.sqlite');
await mkdir(output, { recursive: true });
let host, browser, game, adminPage;
const checks = [];
async function until(read, predicate, description) {
  const deadline = Date.now() + 20000;
  let value;
  do {
    value = await read();
    if (predicate(value)) return value;
    await new Promise((resolve) => setTimeout(resolve, 75));
  } while (Date.now() < deadline);
  throw new Error(description + ': ' + JSON.stringify(value));
}
async function native(text) {
  return until(() => readNativeUi(game.page),
    (labels) => labels.some((label) => label.text === text), 'Native ' + text);
}
async function clickNative(text) {
  const label = (await native(text)).find((label) => label.text === text);
  await game.page.mouse.move(label.x, label.y);
  await game.page.evaluate(() => new Promise((resolve) =>
    requestAnimationFrame(() => requestAnimationFrame(resolve))));
  await game.page.mouse.click(label.x, label.y, { delay: 80 });
}
async function enterGame() {
  let clickedAt = 0;
  await until(async () => {
    const labels = await readNativeUi(game.page);
    if (labels.some((label) => label.text === 'Ready') && Date.now() - clickedAt > 500) {
      clickedAt = Date.now();
      await clickNative('Ready');
    }
    return labels;
  }, (labels) => labels.some((label) => label.text === 'Lvl 1'), 'Native gameplay after Ready');
}
try {
  host = await startWorldHost({ database });
  async function register(username) {
    const response = await fetch(host.url + 'world/accounts/register', {
      method: 'POST', headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ username, password: 'example-password' }),
    });
    assert.equal(response.status, 201);
    return response.json();
  }
  const admin = await register('BanAdmin');
  const player = await register('BanPlayer');
  const db = new DatabaseSync(database);
  db.prepare('UPDATE guests SET is_admin=1 WHERE token=?').run(admin.token);
  db.close();
  browser = await launchBrowser();
  const context = await browser.newContext({ viewport: { width: 1440, height: 980 } });
  await context.addInitScript((token) => localStorage.setItem('cp6_player_id', token), admin.token);
  adminPage = await context.newPage();
  await adminPage.goto(host.url + 'admin');
  await adminPage.getByRole('button', { name: '编辑 BanPlayer', exact: true }).click();
  await adminPage.locator('#ban-current').getByText('当前未封禁', { exact: true }).waitFor();
  game = await observedPage(browser, host.url + '?token=' + player.token);
  await clickNative('Play as guest');
  await skipNativePasskey(game.page);
  await enterGame();
  await adminPage.locator('#ban-duration').fill('1');
  await adminPage.locator('#ban-unit').selectOption('3600');
  await adminPage.locator('#ban-user').click();
  await adminPage.locator('#ban-status').getByText('已封禁，原客户端将显示 BANNED。', { exact: true }).waitFor();
  await native('BANNED');
  await until(() => readNativeUi(game.page), (labels) => labels.some((label) =>
    label.text.startsWith('This ban will expire in ')), 'Native timed ban duration');
  await game.page.screenshot({ path: path.join(output, 'native-timed-ban.png') });
  checks.push('online timed ban opens original BANNED page and native remaining duration');
  await adminPage.locator('#unban-user').click();
  await adminPage.locator('#ban-status').getByText('已解除封禁。', { exact: true }).waitFor();
  await enterGame();
  checks.push('manual unban restores original Ready and gameplay');
  await adminPage.locator('#ban-mode').selectOption('permanent');
  assert.equal(await adminPage.locator('#ban-duration').isDisabled(), true);
  await adminPage.locator('#ban-user').click();
  await native('BANNED');
  await native('This ban is permanent.');
  await game.page.reload();
  await native('BANNED');
  await native('This ban is permanent.');
  await game.page.screenshot({ path: path.join(output, 'native-permanent-ban.png') });
  checks.push('permanent ban survives original-client document reload');
  for (const width of [1440, 390, 360]) {
    await adminPage.setViewportSize({ width, height: 900 });
    assert.ok(await adminPage.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    await adminPage.screenshot({ path: path.join(output, `admin-ban-${width}.png`), fullPage: true });
  }
  await adminPage.locator('#unban-user').click();
  await adminPage.locator('#ban-status').getByText('已解除封禁。', { exact: true }).waitFor();
  const restored = await until(() => readNativeUi(game.page), (labels) =>
    labels.some((label) => ['Ready', 'Play as guest'].includes(label.text)), 'Original unbanned title');
  if (restored.some((label) => label.text === 'Play as guest')) {
    await clickNative('Play as guest');
    await skipNativePasskey(game.page);
  }
  await native('Ready');
  await adminPage.locator('#ban-mode').selectOption('timed');
  await adminPage.locator('#ban-unit').selectOption('1');
  await adminPage.locator('#ban-duration').fill('4');
  await adminPage.locator('#ban-user').click();
  await native('BANNED');
  await native('Ready');
  await enterGame();
  checks.push('timed ban expires automatically and allows Ready without reloading');
  assert.deepEqual(game.errors, []);
  await writeFile(path.join(output, 'report.json'), JSON.stringify({ result: 'pass', checks }, null, 2) + '\n');
  console.log(JSON.stringify({ result: 'pass', output, checks }));
} catch (error) {
  await game?.page.screenshot({ path: path.join(output, 'failure-game.png') }).catch(() => {});
  await adminPage?.screenshot({ path: path.join(output, 'failure-admin.png'), fullPage: true }).catch(() => {});
  console.error(game ? await readNativeUi(game.page).catch(() => []) : []);
  throw error;
} finally {
  await browser?.close();
  await host?.close();
  await rm(temporary, { recursive: true, force: true });
}
