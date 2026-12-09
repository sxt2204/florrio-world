import assert from 'node:assert/strict';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { mkdir, mkdtemp, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { startWorldHost } from './serve.mjs';
import { launchBrowser, observedPage } from './browser.mjs';
import { readNativeUi } from './native-ui.mjs';
import { decodeObservedFrames } from './reconnect-test.mjs';
import { transport } from './protocol.mjs';

// Only durable fixture accounts are seeded. All social actions use the frozen
// client's keyboard and original canvas controls, with read-only observations.
const output = path.resolve(process.env.WORLD_SOCIAL_OUTPUT || 'reports/local/social');
await mkdir(output, { recursive: true });
const temporary = await mkdtemp(path.join(tmpdir(), 'world-social-browser-'));
const database = path.join(temporary, 'guests.sqlite');
let host, browser;
const clients = [];
const until = async (read, predicate, description, timeout = 12000) => {
  const end = Date.now() + timeout;
  let value;
  do {
    value = await read();
    if (predicate(value)) return value;
    await new Promise(resolve => setTimeout(resolve, 50));
  } while (Date.now() < end);
  throw new Error(`${description}: ${JSON.stringify(value)}`);
};
const labels = async client => (await readNativeUi(client.page, 100)).map(label => label.text);
const drawn = client => client.page.evaluate(() => window.__worldProbe.labels);
async function clickPoint(client, x, y) {
  await client.page.mouse.move(x, y);
  await client.page.evaluate(() => new Promise(resolve =>
    requestAnimationFrame(() => requestAnimationFrame(resolve))));
  await client.page.mouse.click(x, y, { delay: 60 });
}
async function clickLabel(client, text) {
  await client.page.waitForTimeout(350);  // Let the native menu opening animation settle.
  const values = await until(() => readNativeUi(client.page),
    values => values.some(label => label.text === text), `original ${text} control`);
  const label = values.find(label => label.text === text);
  await clickPoint(client, label.x, label.y);
}
async function account(name) {
  const first = await observedPage(browser, host.url);
  await clickLabel(first, 'Play as guest');
  const token = await until(() => first.page.evaluate(() => localStorage.getItem('cp6_player_id')),
    value => /^[a-f0-9]{64}$/.test(value ?? ''), 'fixture guest identity');
  const storageState = await first.context.storageState();
  await first.context.close();
  const db = new DatabaseSync(database);
  try {
    db.exec('PRAGMA busy_timeout=2500');
    db.prepare('UPDATE profiles SET name=?,experience=1000000,version=version+1 WHERE account=?')
      .run(name, token);
  } finally { db.close(); }
  const client = await observedPage(browser, host.url, { storageState });
  client.name = name;
  client.errorStacks = [];
  client.page.on('pageerror', error => client.errorStacks.push(error.stack));
  clients.push(client);
  await clickLabel(client, 'Play as guest');
  await clickLabel(client, 'Ready');
  await until(() => labels(client), values => values.some(value => value.startsWith('Lvl ')), 'original flower HUD');
  return client;
}
async function say(client, message) {
  await client.page.keyboard.press('Enter');
  await client.page.waitForTimeout(100);
  await client.page.keyboard.insertText(message);
  await client.page.waitForTimeout(100);
  await client.page.keyboard.press('Enter');
  await client.page.waitForTimeout(200);
}
try {
  host = await startWorldHost({ nativeBinary: path.resolve('build/world/native/world_host_dev'), database });
  browser = await launchBrowser();
  const alice = await account('Social_Alice');
  const bob = await account('Social_Bob');
  await fetch(host.url + 'world/test/fixture?name=empty', { method: 'POST' });
  await say(alice, 'Hello flower');
  await until(() => drawn(bob), values => values.some(value => value.includes('Hello flower')), 'received native local chat');
  await say(bob, '/w Social_Alice 私聊🌸');
  await until(() => drawn(alice), values => values.some(value => value.includes('私聊🌸')), 'received native whisper');
  await say(alice, '/help');
  await until(() => drawn(alice), values => values.some(value => value.includes('/squad-invite')), 'native command help');
  await say(alice, '/guild-create Flowers FL');
  await until(() => drawn(alice), values => values.includes('Guild created.'), 'guild creation committed');
  await say(alice, '/guild-invite Social_Bob');
  await until(() => drawn(bob), values => values.some(value => value.includes('invited to join')), 'guild invitation');
  // Original Guild castle icon in the 1280x900 toolbar.
  await clickPoint(bob, 118, 28);
  await until(() => labels(bob), values => values.includes('Accept'), 'native guild invitation panel');
  await bob.page.waitForTimeout(350);
  await bob.page.screenshot({ path: path.join(output, 'guild-invitation.png') });
  await clickLabel(bob, 'Accept');
  await until(async () => {
    const db = new DatabaseSync(database, { readOnly: true });
    try { return db.prepare('SELECT count(*) AS members FROM guild_members').get().members; }
    finally { db.close(); }
  }, count => count === 2, 'native guild acceptance committed');
  await bob.page.waitForTimeout(350);
  if (!(await labels(bob)).includes('Flowers')) await clickPoint(bob, 118, 28);
  await until(() => labels(bob), values => values.includes('Flowers'), 'native guild name');
  await bob.page.waitForTimeout(350);
  await until(() => labels(bob), values => values.includes('Garden'), 'native guild member map');
  await until(() => labels(bob), values => values.includes('Squad'), 'native guild squad control');
  await until(() => labels(bob), values => values.includes('[FL]'), 'native flower guild tag');
  await bob.page.screenshot({ path: path.join(output, 'guild-roster.png') });
  await clickPoint(bob, 118, 28);
  await until(() => labels(bob), values => !values.includes('Flowers'), 'closed native guild panel');
  await say(alice, '/squad-invite Social_Bob');
  await clickLabel(bob, 'Join');
  await until(() => drawn(bob), values => values.includes('Joined squad.'), 'native squad acceptance committed');
  await say(alice, '/squad squad-only');
  await until(() => drawn(bob), values => values.some(value => value.includes('squad-only')), 'native squad channel');
  await alice.page.screenshot({ path: path.join(output, 'chat-and-squad.png') });
  await clickPoint(alice, 118, 28);
  await until(() => labels(alice), values => values.includes('Flowers'), 'native leader guild panel');
  await alice.page.waitForTimeout(350);
  await until(() => labels(alice), values => values.includes('Kick'), 'native guild leader controls');
  await alice.page.screenshot({ path: path.join(output, 'guild-leader.png') });
  for (const client of clients) {
    assert.deepEqual(client.errors, [], 'original runtime errors');
    assert.deepEqual(client.external, [], 'external requests');
  }
  await writeFile(path.join(output, 'report.json'), JSON.stringify({
    passed: true, localChat: true, whisper: true, guildMenu: true, squadInvite: true,
    runtimeErrors: clients.flatMap(client => client.errors),
  }, null, 2) + '\n');
  console.log('Original browser social chat, commands, guild menu and squad invitation passed');
} catch (error) {
  for (let index = 0; index < clients.length; ++index) {
    await clients[index].page.screenshot({ path: path.join(output, `failure-${index}.png`) }).catch(() => {});
  }
  await writeFile(path.join(output, 'failure.json'), JSON.stringify({
    error: String(error),
    clients: await Promise.all(clients.map(async client => ({
      name: client.name, labels: await readNativeUi(client.page), drawn: await drawn(client),
      errors: client.errors, errorStacks: client.errorStacks,
      requests: (await decodeObservedFrames(client.page)).filter(frame =>
        frame.direction === 'client-to-server' && frame.opcode === transport.client_reliable),
    }))),
    server: host ? await (await fetch(host.url + 'world/test/state')).json() : undefined,
    hostLog: host?.nativeLog,
  }, null, 2) + '\n');
  throw error;
} finally {
  await browser?.close();
  await host?.close();
  await rm(temporary, { recursive: true, force: true });
}
