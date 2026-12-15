import assert from 'node:assert/strict';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { mkdir, mkdtemp, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { startWorldHost } from './serve.mjs';
import { launchBrowser } from './browser.mjs';

const output = path.resolve(process.env.WORLD_BUGS_OUTPUT || 'reports/local/bugs');
const temporary = await mkdtemp(path.join(tmpdir(), 'world-bugs-browser-'));
const database = path.join(temporary, 'accounts.sqlite');
await mkdir(output, { recursive: true });
const checks = [];
const errors = [];
let host, browser;

function db(action) {
  const connection = new DatabaseSync(database);
  try {
    connection.exec('PRAGMA busy_timeout=2500');
    return action(connection);
  } finally {
    connection.close();
  }
}
async function register(username) {
  const response = await fetch(host.url + 'world/accounts/register', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ username, password: 'test-password' }),
  });
  assert.equal(response.status, 201);
  return response.json();
}
async function pageFor(account) {
  const context = await browser.newContext({ viewport: { width: 1440, height: 1000 } });
  if (account) {
    await context.addInitScript(
      (credential) => localStorage.setItem('cp6_player_id', credential), account.token,
    );
  }
  const page = await context.newPage();
  page.on('pageerror', (error) => errors.push(error.message));
  await page.goto(host.url + 'report-bug');
  await page.locator('#bugs[aria-busy="false"]').waitFor({ state: 'attached' });
  return page;
}
async function text(page, selector, value) {
  await page.locator(selector).filter({ hasText: value }).waitFor();
}
async function reportIds(page) {
  await page.locator('#bugs[aria-busy="false"]').waitFor({ state: 'attached' });
  return page.locator('.bug').evaluateAll((nodes) => nodes.map((node) => node.dataset.id));
}
async function layout(page) {
  const overflow = await page.evaluate(() => {
    const width = innerWidth;
    return {
      page: document.documentElement.scrollWidth > width,
      controls: [...document.querySelectorAll('input, textarea, select, button, h1, h2, h3')]
        .filter((node) => node.getClientRects().length)
        .filter((node) => {
          const rect = node.getBoundingClientRect();
          return rect.left < 0 || rect.right > width + 1;
        })
        .map((node) => node.id || node.tagName),
    };
  });
  assert.deepEqual(overflow, { page: false, controls: [] });
}

try {
  host = await startWorldHost({ database });
  const player = await register('GardenPlayer');
  const admin = await register('GardenAdmin');
  db((connection) =>
    connection.prepare('UPDATE guests SET is_admin=1 WHERE token=?').run(admin.token),
  );
  browser = await launchBrowser();
  const anonymous = await pageFor();
  assert.ok(await anonymous.locator('#empty').isVisible());
  assert.ok(await anonymous.locator('#submit').isDisabled());
  assert.ok(await anonymous.locator('#account-message').isVisible());
  assert.equal(await anonymous.locator('#status-filter').inputValue(), 'open');
  assert.equal(await anonymous.locator('#page-size').inputValue(), '10');
  assert.ok(await anonymous.locator('#previous-page').isDisabled());
  assert.ok(await anonymous.locator('#next-page').isDisabled());
  checks.push('anonymous visitors can browse without creating an identity');

  const reporter = await pageFor(player);
  await text(reporter, '#identity', player.username);
  const title = '<img src=x onerror=alert(1)> 传送后无法移动';
  const description = '复现步骤：\n1. 进入花园\n2. 进入传送门\n预期：可以移动。实际：停在原地。';
  await reporter.locator('#title').fill(title);
  await reporter.locator('#description').fill(description);
  await reporter.locator('#submit').click();
  await text(reporter, '#form-message', '已提交');
  await reporter.locator('.bug').waitFor();
  assert.equal(await reporter.locator('.bug h3').textContent(), title);
  assert.equal(await reporter.locator('.description').textContent(), description);
  assert.equal(await reporter.locator('.bug img').count(), 0);
  assert.equal(await reporter.locator('.moderation').count(), 0);
  await anonymous.locator('#refresh').click();
  await anonymous.locator('.bug').waitFor();
  checks.push('players submit with server-recorded names; report HTML renders as plain text');

  await reporter.locator('#title').fill('网络失败时保留草稿');
  await reporter.locator('#description').fill('测试未成功提交时的正文');
  await reporter.route('**/world/bugs', (route) =>
    route.request().method() === 'POST'
      ? route.fulfill({ status: 503, contentType: 'application/json', body: '{"error":"bugs-unavailable"}' })
      : route.continue(),
  );
  await reporter.locator('#submit').click();
  await text(reporter, '#form-message', '暂时不可用');
  assert.equal(await reporter.locator('#title').inputValue(), '网络失败时保留草稿');
  assert.equal(await reporter.locator('#description').inputValue(), '测试未成功提交时的正文');
  await reporter.unroute('**/world/bugs');
  checks.push('failed submissions preserve the report draft');

  const manager = await pageFor(admin);
  const stale = await pageFor(admin);
  await reporter.locator('.replies summary').click();
  await reporter.locator('.reply-input').fill('<img src=x onerror=alert(1)>\n普通玩家回复');
  await reporter.getByRole('button', { name: '发送回复' }).click();
  await text(reporter, '.reply-list', '普通玩家回复');
  assert.equal(await reporter.locator('.reply-input').inputValue(), '');
  assert.equal(await reporter.locator('.reply-list img').count(), 0);
  await text(reporter, '.reply-list .meta', player.username);
  await reporter.locator('.reply-input').fill('失败时保留回复草稿');
  await reporter.route('**/world/bugs/1/replies', (route) =>
    route.request().method() === 'POST'
      ? route.fulfill({ status: 503, contentType: 'application/json', body: '{"error":"bugs-unavailable"}' })
      : route.continue(),
  );
  await reporter.getByRole('button', { name: '发送回复' }).click();
  await text(reporter, '.reply-form .message', '暂时不可用');
  assert.equal(await reporter.locator('.reply-input').inputValue(), '失败时保留回复草稿');
  await reporter.unroute('**/world/bugs/1/replies');
  await anonymous.locator('.replies summary').click();
  await text(anonymous, '.reply-list', '普通玩家回复');
  assert.equal(await anonymous.locator('.reply-form').count(), 0);
  await manager.locator('.replies summary').click();
  await manager.locator('.reply-input').fill('管理员回复：正在排查');
  await manager.getByRole('button', { name: '发送回复' }).click();
  await text(manager, '.reply-list', '正在排查');
  checks.push('players and admins reply with verified names; public reading, plain text and failed drafts work');

  await manager.getByRole('button', { name: '发放奖励', exact: true }).click();
  await text(manager, '.moderation .message', '配置奖励花瓣集合');
  const settings = await manager.context().newPage();
  await settings.goto(host.url + 'admin');
  await settings.locator('#settings-tab').click();
  await settings.locator('#save-settings').waitFor();
  await settings.locator('#add-reward-item').click();
  await settings.locator('#settings-inventory select[aria-label="花瓣"]').selectOption('5');
  await settings.locator('#settings-inventory select[aria-label="稀有度"]').selectOption('0');
  const catalog = await (await fetch(host.url + 'world/admin/catalog', {
    headers: { Authorization: 'Bearer ' + admin.token },
  })).json();
  const rewardLabel = 'Common ' + catalog.petals.find((petal) => petal.type === 5).name;
  assert.equal(await settings.locator('#settings-inventory input').count(), 0);
  await settings.locator('#save-settings').click();
  await text(settings, '#settings-status', '已保存');
  await settings.locator('#reload-settings').click();
  await settings.locator('#settings-inventory .inventory-row').waitFor();
  assert.equal(await settings.locator('#settings-inventory select[aria-label="花瓣"]').inputValue(), '5');
  for (const width of [320, 390, 800, 1440]) {
    await settings.setViewportSize({ width, height: 1000 });
    await layout(settings);
    await settings.screenshot({ path: path.join(output, `reward-settings-${width}.png`), fullPage: true });
  }
  await manager.getByRole('button', { name: '发放奖励', exact: true }).click();
  await text(manager, '.reward', rewardLabel);
  assert.equal(await manager.getByRole('button', { name: '发放奖励', exact: true }).count(), 0);
  await stale.getByRole('button', { name: '发放奖励', exact: true }).click();
  await text(stale, '.moderation .message', '已发放奖励');
  await anonymous.locator('#refresh').click();
  await text(anonymous, '.reward', rewardLabel);
  checks.push('global reward collection saves and fits mobile; admin awards once and everyone sees the petal');

  await manager.locator('.moderation select').selectOption('in-progress');
  await manager.getByRole('button', { name: '保存状态' }).click();
  await text(manager, '#list-message', '状态已保存');
  assert.deepEqual(await reportIds(manager), []);
  await manager.locator('#status-filter').selectOption('');
  await text(manager, '.status', '正在处理');
  assert.equal(await manager.locator('.status').textContent(), '正在处理');
  await stale.locator('.moderation select').selectOption('resolved');
  await stale.getByRole('button', { name: '保存状态' }).click();
  await text(stale, '.moderation .message', '其他管理员修改');
  assert.equal(await stale.locator('.moderation select').inputValue(), 'resolved');
  await stale.locator('#refresh').click();
  await stale.locator('#empty').waitFor();
  assert.deepEqual(await reportIds(stale), []);
  await stale.locator('#status-filter').selectOption('');
  await text(stale, '.status', '正在处理');
  checks.push('admin state changes persist; stale edits show a conflict and preserve selection');

  await reporter.locator('#refresh').click();
  await reporter.locator('#empty').waitFor();
  assert.deepEqual(await reportIds(reporter), []);
  await reporter.locator('#status-filter').selectOption('resolved');
  await reporter.locator('#empty').waitFor();
  assert.equal(await reporter.locator('.bug').count(), 0);
  await reporter.locator('#status-filter').selectOption('in-progress');
  await reporter.locator('.bug').waitFor();
  checks.push('other users see updated states and can filter reports');

  await manager.locator('.moderation select').selectOption('resolved');
  await manager.getByRole('button', { name: '保存状态' }).click();
  await text(manager, '.status', '处理完毕');
  await manager.locator('.replies summary').click();
  await text(manager, '.reply-list', '正在排查');
  for (const width of [320, 390, 800, 1440]) {
    await manager.setViewportSize({ width, height: 1000 });
    await layout(manager);
    await manager.screenshot({ path: path.join(output, `admin-${width}.png`), fullPage: true });
  }
  checks.push('report text and admin controls fit 320, 390, 800 and 1440 pixel viewports');
  await manager.getByRole('button', { name: '删除报告 #1', exact: true }).click();
  await manager.getByRole('button', { name: '取消', exact: true }).click();
  assert.equal(await manager.locator('.bug').count(), 1);
  await manager.getByRole('button', { name: '删除报告 #1', exact: true }).click();
  await manager.locator('#delete-dialog').getByRole('button', { name: '删除报告', exact: true }).click();
  await text(manager, '#list-message', '报告已删除');
  assert.equal(await manager.locator('.bug').count(), 0);
  checks.push('deletion requires confirmation; cancel retains the report');

  const { expectedIds, resolvedId } = db((connection) => {
    const insert = connection.prepare(
      "INSERT INTO bug_reports(account,username,title,description) VALUES(?,'GardenPlayer',?,'问题详情')",
    );
    connection.exec('BEGIN');
    const ids = [];
    for (let i = 0; i < 55; i++) {
      ids.unshift(String(insert.run(player.token, '分页报告 ' + i).lastInsertRowid));
    }
    const resolved = connection.prepare(
      "INSERT INTO bug_reports(account,username,title,description,status) VALUES(?,'GardenPlayer','已处理报告','问题详情','resolved')",
    ).run(player.token);
    connection.exec('COMMIT');
    return { expectedIds: ids, resolvedId: String(resolved.lastInsertRowid) };
  });
  const paginated = await pageFor();
  assert.equal(await paginated.locator('#status-filter').inputValue(), 'open');
  assert.deepEqual(await reportIds(paginated), expectedIds.slice(0, 10));
  assert.ok(await paginated.locator('#previous-page').isDisabled());
  for (let page = 1; page < 5; page++) {
    await paginated.locator('#next-page').click();
    assert.deepEqual(await reportIds(paginated), expectedIds.slice(page * 10, (page + 1) * 10));
  }
  await paginated.route('**/world/bugs?*before=*', (route) =>
    route.fulfill({ status: 503, contentType: 'application/json', body: '{"error":"bugs-unavailable"}' }),
  );
  await paginated.locator('#next-page').click();
  await text(paginated, '#list-message', '暂时不可用');
  assert.deepEqual(await reportIds(paginated), expectedIds.slice(40, 50));
  await text(paginated, '#page-info', '第 5 页');
  assert.ok(await paginated.locator('#next-page').isEnabled());
  await paginated.unroute('**/world/bugs?*before=*');
  await paginated.locator('#next-page').click();
  assert.deepEqual(await reportIds(paginated), expectedIds.slice(50));
  assert.ok(await paginated.locator('#next-page').isDisabled());
  await text(paginated, '#page-info', '共 6 页');
  await paginated.locator('#previous-page').click();
  assert.deepEqual(await reportIds(paginated), expectedIds.slice(40, 50));
  checks.push('pending reports paginate by 10 across API batches; failed page loads retain the current page and can retry');

  for (const size of [20, 50]) {
    await paginated.locator('#page-size').selectOption(String(size));
    assert.deepEqual(await reportIds(paginated), expectedIds.slice(0, size));
    assert.ok(await paginated.locator('#previous-page').isDisabled());
    await paginated.locator('#next-page').click();
    assert.deepEqual(await reportIds(paginated), expectedIds.slice(size, size * 2));
  }
  await paginated.reload();
  await reportIds(paginated);
  await paginated.locator('#page-size').selectOption('all');
  assert.deepEqual(await reportIds(paginated), expectedIds);
  assert.ok(await paginated.locator('#previous-page').isDisabled());
  assert.ok(await paginated.locator('#next-page').isDisabled());
  await text(paginated, '#page-info', '共 55 条');
  await paginated.locator('#status-filter').selectOption('resolved');
  assert.deepEqual(await reportIds(paginated), [resolvedId]);
  await paginated.locator('#status-filter').selectOption('');
  assert.deepEqual(await reportIds(paginated), [resolvedId, ...expectedIds]);
  await paginated.locator('#page-size').selectOption('10');
  await paginated.locator('#next-page').click();
  await reportIds(paginated);
  await paginated.locator('#status-filter').selectOption('open');
  assert.deepEqual(await reportIds(paginated), expectedIds.slice(0, 10));
  assert.ok(await paginated.locator('#previous-page').isDisabled());
  for (const width of [320, 390, 800, 1440]) {
    await paginated.setViewportSize({ width, height: 1000 });
    await layout(paginated);
    await paginated.screenshot({ path: path.join(output, `pagination-${width}.png`), fullPage: true });
  }
  checks.push('20, 50 and all page sizes preserve order without duplicates; status changes reset pagination and fit mobile');

  await manager.locator('#status-filter').selectOption('open');
  await manager.locator('#page-size').selectOption('50');
  assert.deepEqual(await reportIds(manager), expectedIds.slice(0, 50));
  await manager.locator('#next-page').click();
  assert.deepEqual(await reportIds(manager), expectedIds.slice(50));
  for (let remaining = 5; remaining > 0; remaining--) {
    const deletedId = await manager.locator('.bug').first().getAttribute('data-id');
    await manager.getByRole('button', { name: '删除报告', exact: false }).first().click();
    await manager.locator('#delete-dialog').getByRole('button', { name: '删除报告', exact: true }).click();
    await manager.locator(`.bug[data-id="${deletedId}"]`).waitFor({ state: 'detached' });
    await text(manager, '#list-message', '报告已删除');
    assert.deepEqual(
      await reportIds(manager),
      remaining > 1 ? expectedIds.slice(expectedIds.length - remaining + 1) : expectedIds.slice(0, 50),
    );
  }
  assert.ok(await manager.locator('#previous-page').isDisabled());
  assert.ok(await manager.locator('#next-page').isDisabled());
  checks.push('deleting every report on the final page returns to the nearest remaining page');

  db((connection) =>
    connection.prepare('UPDATE guests SET is_admin=0 WHERE token=?').run(admin.token),
  );
  await manager.locator('.moderation select').first().selectOption('closed');
  await manager.getByRole('button', { name: '保存状态' }).first().click();
  await text(manager, '#identity', admin.username);
  await manager.locator('.moderation').first().waitFor({ state: 'hidden' });
  assert.ok(await manager.locator('#submit').isEnabled());
  await manager.locator('.replies summary').first().click();
  await manager.locator('.reply-input').first().fill('权限撤销后仍可回复');
  await manager.getByRole('button', { name: '发送回复' }).first().click();
  await text(manager, '.reply-list', '权限撤销后仍可回复');
  checks.push('revoking admin access hides management controls and retains reporting rights');
  assert.deepEqual(errors, []);
  await writeFile(path.join(output, 'result.json'), JSON.stringify({ passed: true, checks }, null, 2) + '\n');
  console.log(JSON.stringify({ passed: true, checks, output }, null, 2));
} finally {
  await browser?.close();
  await host?.close();
  await rm(temporary, { recursive: true, force: true });
}
