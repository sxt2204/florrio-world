import assert from 'node:assert/strict';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { mkdir, mkdtemp, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { startWorldHost } from './serve.mjs';
import { launchBrowser, observedPage } from './browser.mjs';
import { readNativeUi, skipNativePasskey } from './native-ui.mjs';

const output = path.resolve(process.env.WORLD_ACCOUNT_OUTPUT || 'reports/local/accounts');
await mkdir(output, { recursive: true });
const temporary = await mkdtemp(path.join(tmpdir(), 'world-accounts-browser-'));
const database = path.join(temporary, 'accounts.sqlite');
const username = 'TokenPetal';
const password = 'example-password';
let host, browser, observed;
const checks = [];

async function until(read, predicate, description) {
  const deadline = Date.now() + 15000;
  let value;
  do {
    value = await read();
    if (predicate(value)) return value;
    await new Promise((resolve) => setTimeout(resolve, 50));
  } while (Date.now() < deadline);
  throw new Error(`${description}: ${JSON.stringify(value)}`);
}
async function clickNative(text) {
  const labels = await until(
    () => readNativeUi(observed.page),
    (values) => values.some((label) => label.text === text),
    `Native ${text} button`,
  );
  const target = labels.find((label) => label.text === text);
  await observed.page.mouse.move(target.x, target.y);
  await observed.page.evaluate(
    () => new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve))),
  );
  await observed.page.mouse.click(target.x, target.y, { delay: 60 });
}
function withDatabase(action) {
  const db = new DatabaseSync(database);
  try {
    db.exec('PRAGMA busy_timeout=2500');
    return action(db);
  } finally {
    db.close();
  }
}
async function assertLayout() {
  assert.ok(
    await observed.page.evaluate(() => {
      const controls = Array.from(document.querySelectorAll('input, textarea, button'));
      return (
        document.documentElement.scrollWidth <= window.innerWidth &&
        controls
          .filter((element) => element.getClientRects().length)
          .every((element) => {
            const box = element.getBoundingClientRect();
            return box.left >= 0 && box.right <= window.innerWidth;
          })
      );
    }),
    'Account controls must fit the viewport',
  );
}
async function loginTitle() {
  await until(
    () => observed.page.evaluate(() => Boolean(window.Module?.calledRun)),
    Boolean,
    'Original runtime initialization',
  );
  await clickNative('Play as guest');
  await skipNativePasskey(observed.page);
  const labels = await until(
    () => readNativeUi(observed.page),
    (values) =>
      values.some((label) => label.text === username) &&
      values.some((label) => label.text === 'Ready'),
    'Registered native title',
  );
  assert.ok(!labels.some((label) => label.text === 'This pretty little flower is called...'));
}

try {
  host = await startWorldHost({ database });
  browser = await launchBrowser();
  observed = await observedPage(browser, host.url);
  const page = observed.page;
  const originalToken = await until(
    () => page.evaluate(() => localStorage.getItem('cp6_player_id')),
    (value) => /^[0-9a-f]{64}$/.test(value ?? ''),
    'Existing guest identity',
  );
  await page.goto(host.url + 'register');
  await page.locator('#register-tab').press('End');
  await page.locator('#use-local-token').click();
  assert.equal(await page.locator('#login-token').inputValue(), originalToken);
  await page.locator('#password').fill(password);
  await page.locator('#submit').click();
  await page.locator('#username:visible').waitFor();
  await page.locator('#username').fill('GuestPetal');
  await page.locator('#submit').click();
  await page.getByText('密码已设置').waitFor();
  assert.equal(await page.locator('#account-token').inputValue(), originalToken);
  await page.locator('#token-tab').click();
  await page.locator('#username').fill('GuestPetal');
  await page.locator('#password').fill(password);
  await page.locator('#submit').click();
  await page.locator('#result:not([hidden])').waitFor();
  assert.equal(await page.locator('#account-token').inputValue(), originalToken);
  checks.push('unnamed guest sets a permanent name and recovers the same token by password');
  await page.locator('#register-tab').click();
  await page.locator('#username').fill('bad__name');
  await page.locator('#password').fill(password);
  await page.locator('#submit').click();
  await page.getByText('用户名不符合命名规则。', { exact: true }).waitFor();
  assert.equal(
    withDatabase((db) => db.prepare('SELECT count(*) AS n FROM guests').get().n),
    1,
  );
  await page.locator('#username').fill(username);
  await page.locator('#submit').click();
  await page.locator('#result:not([hidden])').waitFor();
  const token = withDatabase(
    (db) => db.prepare('SELECT account FROM profiles WHERE name=?').get(username).account,
  );
  const loginLink = host.url + '?token=' + token;
  assert.equal(await page.locator('#account-token').inputValue(), token);
  assert.equal(await page.locator('#login-url').inputValue(), loginLink);
  assert.notEqual(token, originalToken);
  assert.equal(await page.evaluate(() => localStorage.getItem('cp6_player_id')), originalToken);
  await assertLayout();
  await page.screenshot({ path: path.join(output, 'register-desktop.png'), fullPage: true });
  checks.push('registration creates the named account without switching the current browser');

  // Keep clipboard verification inside the isolated test page.
  await page.evaluate(() =>
    Object.defineProperty(navigator, 'clipboard', {
      configurable: true,
      value: {
        writeText: async (value) => {
          window.__accountCopied = value;
        },
      },
    }),
  );
  await page.locator('#copy-link').click();
  assert.equal(await page.evaluate(() => window.__accountCopied), loginLink);
  await page.evaluate(() => Object.defineProperty(navigator, 'clipboard', { value: undefined }));
  await page.locator('#copy-link').click();
  assert.equal(
    await page
      .locator('#login-url')
      .evaluate((element) => element.selectionEnd - element.selectionStart),
    loginLink.length,
  );
  checks.push('copy link and unavailable clipboard fallback');

  await page.locator('#token-tab').click();
  await page.locator('#password').fill('incorrect-password');
  await page.locator('#submit').click();
  await page.getByText('用户名或密码错误。', { exact: true }).waitFor();
  assert.ok(await page.locator('#result').isHidden());
  await page.locator('#username').fill(username.toUpperCase());
  await page.locator('#password').fill(password);
  await page.locator('#submit').click();
  await page.locator('#result:not([hidden])').waitFor();
  assert.equal(await page.locator('#account-token').inputValue(), token);
  await page.setViewportSize({ width: 390, height: 844 });
  await assertLayout();
  await page.screenshot({ path: path.join(output, 'lookup-mobile.png'), fullPage: true });
  await page.locator('#reset-password-tab').click();
  await assertLayout();
  await page.locator('#login-token').fill(token);
  await page.locator('#password').fill('replacement-password');
  await page.locator('#submit').click();
  await page.getByText('密码已设置').waitFor();
  assert.equal(await page.locator('#result-name').textContent(), username);
  await page.locator('#token-tab').click();
  await page.locator('#username').fill(username);
  await page.locator('#password').fill('replacement-password');
  await page.locator('#submit').click();
  await page.locator('#result:not([hidden])').waitFor();
  assert.equal(await page.locator('#login-url').inputValue(), loginLink);
  checks.push('manual token reset and password login on mobile');
  await page.setViewportSize({ width: 1280, height: 900 });
  checks.push('wrong-password rejection, case-insensitive recovery and mobile layout');

  withDatabase((db) =>
    db.prepare('UPDATE profiles SET experience=1234 WHERE account=?').run(token),
  );
  await page.locator('#enter-game').click();
  await page.waitForURL(host.url);
  await loginTitle();
  assert.equal(await page.evaluate(() => localStorage.getItem('cp6_player_id')), token);
  await page.screenshot({ path: path.join(output, 'registered-title.png') });
  await clickNative('Ready');
  await until(
    () => readNativeUi(page),
    (values) =>
      values.some(
        (label) => label.text === username && label.x >= 80 && label.x <= 280 && label.y < 108,
      ) && values.some((label) => /^Lvl /.test(label.text)),
    'Registered in-game nickname HUD',
  );
  await page.screenshot({ path: path.join(output, 'registered-ingame.png') });
  assert.equal(
    withDatabase((db) => db.prepare('SELECT count(*) AS n FROM guests').get().n),
    2,
  );
  assert.equal(
    withDatabase(
      (db) => db.prepare('SELECT experience FROM profiles WHERE account=?').get(token).experience,
    ),
    1234,
  );
  checks.push('token link replaces an existing guest before the original client connects');
  checks.push('original title and in-game HUD use the registered name and saved progress');

  await page.reload();
  await loginTitle();
  assert.equal(await page.evaluate(() => localStorage.getItem('cp6_player_id')), token);
  checks.push('refresh keeps the same registered account');

  await page.goto(host.url + '?token=' + 'f'.repeat(64));
  await page.locator('#errorDialog').waitFor({ state: 'visible' });
  assert.equal(await page.locator('script[src="/client.js"]').count(), 0);
  assert.equal(await page.evaluate(() => localStorage.getItem('cp6_player_id')), token);
  assert.equal(
    withDatabase((db) => db.prepare('SELECT count(*) AS n FROM guests').get().n),
    2,
  );
  checks.push('unknown token never starts a client or creates a guest');
  assert.deepEqual(observed.errors, []);
  assert.deepEqual(observed.external, []);
  await writeFile(
    path.join(output, 'report.json'),
    JSON.stringify({ result: 'pass', checks }, null, 2) + '\n',
  );
  console.log(JSON.stringify({ result: 'pass', output, checks }));
} catch (error) {
  await observed?.page
    .screenshot({ path: path.join(output, 'failure.png'), fullPage: true })
    .catch(() => {});
  const labels = observed ? await readNativeUi(observed.page).catch(() => []) : [];
  await writeFile(
    path.join(output, 'failure.json'),
    JSON.stringify(
      { error: String(error), checks, labels, errors: observed?.errors ?? [] },
      null,
      2,
    ) + '\n',
  );
  throw error;
} finally {
  await browser?.close();
  await host?.close();
  await rm(temporary, { recursive: true, force: true });
}
