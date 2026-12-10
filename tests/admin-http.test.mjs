import assert from 'node:assert/strict';
import test from 'node:test';
import path from 'node:path';
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { mkdtemp, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { startWorldHost } from '../tools/client/serve.mjs';

function sql(database, query, values = []) {
  return JSON.parse(
    execFileSync(
      'python3',
      [
        '-c',
        'import sqlite3,json,sys\n' +
          'with sqlite3.connect(sys.argv[1]) as db:\n' +
          ' result=db.execute(sys.argv[2],json.loads(sys.argv[3]))\n' +
          ' print(json.dumps(result.fetchall()))\n',
        database,
        query,
        JSON.stringify(values),
      ],
      { encoding: 'utf8' },
    ),
  );
}

test(
  'admin HTTP authorization, profile edits, starter grants, guest policy and drop multiplier',
  { timeout: 60000 },
  async () => {
    const directory = await mkdtemp(path.join(tmpdir(), 'world-admin-http-'));
    const database = path.join(directory, 'accounts.sqlite');
    let host;
    let admin;
    const request = (route, { method = 'GET', body, token = admin?.token, headers = {} } = {}) =>
      fetch(host.url + 'world/admin/' + route, {
        method,
        headers: {
          'Content-Type': 'application/json',
          ...(token ? { Authorization: 'Bearer ' + token } : {}),
          ...headers,
        },
        body:
          body === undefined ? undefined : typeof body === 'string' ? body : JSON.stringify(body),
      });
    const register = async (username) => {
      const response = await fetch(host.url + 'world/accounts/register', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ username, password: 'test-password' }),
      });
      assert.equal(response.status, 201);
      return response.json();
    };
    const profile = async (id) => {
      const response = await request('users/' + id);
      assert.equal(response.status, 200);
      return response.json();
    };
    try {
      host = await startWorldHost({ database });
      const policy = async () => {
        const response = await fetch(host.url + 'world/accounts/policy');
        assert.equal(response.status, 200);
        assert.equal(response.headers.get('cache-control'), 'no-store');
        return response.json();
      };
      assert.deepEqual(await policy(), { allowGuests: true });
      for (const route of ['admin', 'admin/', 'admin.html', 'admin.js', 'admin.css']) {
        const response = await fetch(host.url + route);
        assert.equal(response.status, 200);
        assert.equal(response.headers.get('cache-control'), 'no-store');
        assert.equal(response.headers.get('referrer-policy'), 'no-referrer');
      }
      admin = await register('AdminUser');
      const player = await register('PlayerUser');
      const id = createHash('sha256')
        .update('passkey-user/1:' + player.token)
        .digest('hex');
      for (const route of ['users', 'catalog', 'starter-grant', 'settings', 'users/' + id]) {
        assert.equal((await request(route, { token: '' })).status, 401);
        assert.equal((await request(route, { token: 'a'.repeat(64) })).status, 401);
        assert.equal((await request(route)).status, 403);
      }
      assert.equal((await request('starter-grant', { method: 'PUT', body: {} })).status, 403);
      assert.equal(
        (await request('settings', { method: 'PUT', body: { version: '0', allowGuests: false } }))
          .status,
        403,
      );
      const notice = { message: '全局通知\nAdmin announcement', color: '#12AbEf' };
      for (const [token, status] of [['', 401], ['a'.repeat(64), 401], [admin.token, 403]]) {
        assert.equal(
          (await request('notices', { method: 'POST', body: notice, token })).status,
          status,
        );
      }
      sql(database, 'UPDATE guests SET is_admin=1 WHERE token=?', [admin.token]);
      for (const body of [notice, { ...notice, message: 'a'.repeat(512), color: '#000000' }]) {
        const response = await request('notices', { method: 'POST', body });
        assert.equal(response.status, 200);
        assert.deepEqual(await response.json(), { recipients: 0 });
        assert.equal(response.headers.get('cache-control'), 'no-store');
      }
      for (const body of [
        '{',
        {},
        { message: 'missing color' },
        { color: '#ffffff' },
        { ...notice, message: '' },
        { ...notice, message: ' \n ' },
        { ...notice, message: 'a'.repeat(513) },
        { ...notice, message: '中'.repeat(171) },
        { ...notice, message: 'before\0after' },
        { ...notice, message: 'before\u001bafter' },
        { ...notice, message: '\ud800' },
        { ...notice, message: 42 },
        { ...notice, color: '#12345g' },
        { ...notice, color: '#fff' },
        { ...notice, color: '123456' },
        { ...notice, color: '#1234567' },
        { ...notice, color: [18, 171, 239] },
      ]) {
        assert.equal((await request('notices', { method: 'POST', body })).status, 400);
      }
      assert.equal(
        (
          await request('notices', {
            method: 'POST',
            headers: { 'Content-Type': 'text/plain' },
            body: notice,
          })
        ).status,
        415,
      );
      assert.equal((await request('settings', { method: 'POST', body: {} })).status, 405);
      const initialSettings = await (await request('settings')).json();
      assert.deepEqual(initialSettings, {
        version: '0',
        allowGuests: true,
        baseDropMultiplier: 1,
      });
      assert.equal(
        (
          await request('settings', {
            method: 'PUT',
            body: { version: initialSettings.version, allowGuests: false, baseDropMultiplier: 5 },
          })
        ).status,
        200,
      );
      const settings = await (await request('settings')).json();
      assert.deepEqual(settings, { version: '1', allowGuests: false, baseDropMultiplier: 5 });
      assert.deepEqual(await policy(), { allowGuests: false });
      assert.equal(
        (await request('settings', { method: 'PUT', body: initialSettings })).status,
        409,
      );
      for (const body of [
        '{',
        {},
        { version: settings.version },
        { version: settings.version, allowGuests: 'false' },
        { version: settings.version, allowGuests: 0 },
        { version: settings.version, allowGuests: null },
        { version: 1, allowGuests: true },
        { version: '-1', allowGuests: true },
        { version: '9223372036854775807', allowGuests: true },
        ...[undefined, null, false, '2', 0, -1, 1.5, 4294967296, 1e100, [], {}].map(
          (baseDropMultiplier) => ({ ...settings, allowGuests: true, baseDropMultiplier }),
        ),
      ]) {
        assert.equal((await request('settings', { method: 'PUT', body })).status, 400);
      }
      assert.equal(
        (
          await request('settings', {
            method: 'PUT',
            headers: { 'Content-Type': 'text/plain' },
            body: settings,
          })
        ).status,
        415,
      );
      assert.deepEqual(await (await request('settings')).json(), settings);
      sql(database, 'INSERT INTO guilds(id,name,tag,leader) VALUES(?,?,?,?)', [
        'test-guild',
        'Flowers',
        'FL',
        player.token,
      ]);
      sql(database, 'INSERT INTO guild_members(account,guild_id) VALUES(?,?)', [
        player.token,
        'test-guild',
      ]);
      const listResponse = await request('users');
      assert.equal(listResponse.status, 200);
      const listing = await listResponse.text();
      assert.ok(
        !listing.includes(player.token) && !listing.includes(admin.token),
        'Never expose login tokens',
      );
      const users = JSON.parse(listing).users;
      assert.equal(users.length, 2);
      assert.equal(users.find((user) => user.isAdmin).name, 'AdminUser');
      assert.equal(users.find((user) => user.id === id).online, false);
      assert.equal(users.find((user) => user.id === id).guild.name, 'Flowers');
      const catalog = await (await request('catalog')).json();
      assert.equal(catalog.maxLevel, 200);
      assert.ok(catalog.petals.some((petal) => petal.type === 5 && petal.rarities.includes(0)));
      let user = await profile(id);
      assert.equal(user.level, 1);
      const originalVersion = user.version;
      const update = {
        version: user.version,
        inventory: [{ type: 1, rarity: 0, count: 2 }],
        level: 20,
      };
      assert.equal((await request('users/' + id, { method: 'PATCH', body: update })).status, 200);
      user = await profile(id);
      assert.equal(user.level, 20);
      assert.equal(user.inventory.find((item) => item.type === 1).count, 2);
      assert.equal(
        sql(database, 'SELECT count(*) FROM equipment WHERE account=?', [player.token])[0][0],
        2,
      );
      assert.equal((await request('users/' + id, { method: 'PATCH', body: update })).status, 409);
      assert.notEqual(user.version, originalVersion);
      for (const body of [
        '{',
        { version: user.version, level: 201 },
        { version: user.version, level: 0 },
        { version: user.version, level: 2.5 },
        { version: user.version, inventory: [{ type: 1, rarity: 0, count: -1 }] },
        { version: user.version, inventory: [{ type: 1, rarity: 0, count: 4294967296 }] },
        { version: user.version, inventory: [{ type: 119, rarity: 0, count: 1 }] },
        { version: user.version, inventory: [{ type: 1, rarity: 10, count: 1 }] },
        {
          version: user.version,
          inventory: [
            { type: 1, rarity: 0, count: 1 },
            { type: 1, rarity: 0, count: 3 },
          ],
        },
      ]) {
        assert.equal((await request('users/' + id, { method: 'PATCH', body })).status, 400);
      }
      assert.deepEqual(await profile(id), user, 'Invalid edits must be atomic');
      // Inventory-only edits preserve XP between level thresholds.
      sql(database, 'UPDATE profiles SET experience=experience+1 WHERE account=?', [player.token]);
      user = await profile(id);
      assert.equal(
        (
          await request('users/' + id, {
            method: 'PATCH',
            body: {
              version: user.version,
              inventory: [{ type: 5, rarity: 0, count: 0 }],
            },
          })
        ).status,
        200,
      );
      assert.equal((await profile(id)).experience, user.experience);
      sql(database, 'INSERT INTO talents(account,id) VALUES(?,7)', [player.token]);
      user = await profile(id);
      assert.equal(
        (
          await request('users/' + id, {
            method: 'PATCH',
            body: { version: user.version, level: 1 },
          })
        ).status,
        200,
      );
      assert.equal(
        sql(database, 'SELECT count(*) FROM talents WHERE account=?', [player.token])[0][0],
        0,
      );
      assert.equal((await profile(id)).level, 1);
      let grant = await (await request('starter-grant')).json();
      assert.deepEqual(grant.inventory, [
        { type: 1, rarity: 0, count: 5 },
        { type: 5, rarity: 0, count: 1 },
      ]);
      const updatedGrant = [{ type: 5, rarity: 0, count: 3 }];
      assert.equal(
        (
          await request('starter-grant', {
            method: 'PUT',
            body: { version: grant.version, inventory: updatedGrant },
          })
        ).status,
        200,
      );
      assert.equal((await request('starter-grant', { method: 'PUT', body: grant })).status, 409);
      assert.deepEqual(
        sql(database, 'SELECT type,rarity,count FROM inventory WHERE account=? AND count>0', [
          player.token,
        ]),
        [[1, 0, 2]],
      );
      const fresh = await register('FreshPlayer');
      assert.deepEqual(
        sql(database, 'SELECT type,rarity,count FROM inventory WHERE account=?', [fresh.token]),
        [[5, 0, 3]],
      );
      assert.equal(
        sql(database, 'SELECT count(*) FROM equipment WHERE account=? AND type=5', [
          fresh.token,
        ])[0][0],
        3,
      );
      await host.close();
      host = await startWorldHost({ database });
      assert.deepEqual(await (await request('settings')).json(), settings);
      assert.deepEqual(await policy(), { allowGuests: false });
      grant = await (await request('starter-grant')).json();
      assert.deepEqual(grant.inventory, updatedGrant);
      assert.equal((await profile(id)).level, 1);
      assert.equal(
        (
          await request('starter-grant', {
            method: 'PUT',
            body: { version: grant.version, inventory: [] },
          })
        ).status,
        200,
      );
      const empty = await register('EmptyPlayer');
      assert.deepEqual(
        sql(database, 'SELECT type FROM inventory WHERE account=?', [empty.token]),
        [],
      );
      assert.deepEqual(
        sql(database, 'SELECT type FROM equipment WHERE account=?', [empty.token]),
        [],
      );
      const afterRestart = await register('RestartPlayer');
      assert.deepEqual(
        sql(database, 'SELECT type FROM inventory WHERE account=?', [afterRestart.token]),
        [],
      );
      sql(database, 'UPDATE guests SET is_admin=0 WHERE token=?', [admin.token]);
      assert.equal((await request('users')).status, 403);
      assert.equal((await request('notices', { method: 'POST', body: notice })).status, 403);
      assert.equal((await request('settings', { method: 'PUT', body: settings })).status, 403);
      assert.deepEqual(await policy(), { allowGuests: false });
      assert.equal(
        (await request('users/' + id, { method: 'PATCH', body: { version: '0', level: 2 } }))
          .status,
        403,
      );
      assert.equal(sql(database, 'PRAGMA foreign_key_check').length, 0);
    } finally {
      await host?.close();
      await rm(directory, { recursive: true, force: true });
    }
  },
);
