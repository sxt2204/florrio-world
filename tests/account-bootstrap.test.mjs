import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';
import vm from 'node:vm';

const source = readFileSync(new URL('../web/bootstrap.js', import.meta.url), 'utf8');
const token = 'a1'.repeat(32);
function boot(url, { fetch = async () => ({ ok: true }), blockedStorage = false } = {}) {
  const storage = new Map([
    ['cp6_player_id', 'previous-account'],
    ['other-setting', 'preserved'],
  ]);
  const scripts = [];
  const events = [];
  const elements = new Map(
    ['loading', 'canvas', 'errorDialog'].map((id) => [id, { style: {}, textContent: '' }]),
  );
  const window = {
    location: { href: url },
    fetch: async (...args) => {
      events.push('verify');
      return fetch(...args);
    },
    localStorage: {
      setItem(key, value) {
        if (blockedStorage) throw new Error('Storage blocked');
        events.push('store');
        storage.set(key, value);
      },
      getItem: (key) => storage.get(key),
    },
    history: {
      replaceState(_state, _unused, value) {
        events.push('history');
        window.location.href = new URL(value, window.location.href).href;
      },
    },
    document: {
      getElementById: (id) => elements.get(id),
      createElement: () => ({}),
      body: {
        appendChild(script) {
          events.push('client');
          scripts.push({ ...script, tokenAtStartup: storage.get('cp6_player_id') });
        },
      },
    },
  };
  const done = vm.runInNewContext(source, { window, URL });
  return { done, window, scripts, storage, elements, events };
}

test('a token link verifies and replaces an existing account before any client code starts', async () => {
  let release;
  const calls = [];
  const runtime = boot(`http://localhost:8490/?other=1&token=${token}#settings`, {
    fetch: (...args) => {
      calls.push(args);
      return new Promise((resolve) => (release = resolve));
    },
  });
  assert.equal(runtime.storage.get('cp6_player_id'), 'previous-account');
  assert.equal(runtime.scripts.length, 0);
  assert.equal(calls[0][0], '/world/accounts/verify');
  assert.deepEqual(JSON.parse(calls[0][1].body), { token });
  release({ ok: true });
  await runtime.done;
  assert.equal(runtime.scripts.length, 1);
  assert.equal(runtime.scripts[0].src, '/client.js');
  assert.equal(runtime.scripts[0].tokenAtStartup, token);
  assert.equal(runtime.storage.get('other-setting'), 'preserved');
  assert.equal(runtime.window.location.href, 'http://localhost:8490/?other=1#settings');
  assert.deepEqual(runtime.events, ['verify', 'store', 'history', 'client']);
});

test('ordinary visits retain the existing account and startup path', async () => {
  const runtime = boot('http://localhost:8490/?other=1');
  await runtime.done;
  assert.equal(runtime.scripts[0].tokenAtStartup, 'previous-account');
  assert.deepEqual(runtime.events, ['client']);
});

test('empty, malformed and ambiguous token links never start a different account', async () => {
  for (const query of ['', 'unknown', 'A'.repeat(64), `${token}&token=${token}`]) {
    const runtime = boot(`http://localhost:8490/?token=${query}`);
    await runtime.done;
    assert.equal(runtime.scripts.length, 0);
    assert.equal(runtime.storage.get('cp6_player_id'), 'previous-account');
    assert.equal(runtime.elements.get('errorDialog').style.display, 'block');
    assert.deepEqual(runtime.events, []);
  }
});

test('unknown tokens and backend failures stop before storage or client startup', async () => {
  for (const fetch of [
    async () => ({ ok: false, status: 401 }),
    async () => ({ ok: false, status: 503 }),
    async () => {
      throw new Error('Network unavailable');
    },
  ]) {
    const runtime = boot(`http://localhost:8490/?token=${token}`, { fetch });
    await runtime.done;
    assert.equal(runtime.scripts.length, 0);
    assert.equal(runtime.storage.get('cp6_player_id'), 'previous-account');
    assert.equal(runtime.elements.get('canvas').style.display, 'none');
    assert.equal(runtime.elements.get('errorDialog').style.display, 'block');
    assert.deepEqual(runtime.events, ['verify']);
  }
});

test('blocked local storage prevents the original client from using the previous account', async () => {
  const runtime = boot(`http://localhost:8490/?token=${token}`, { blockedStorage: true });
  await runtime.done;
  assert.equal(runtime.scripts.length, 0);
  assert.equal(runtime.elements.get('errorDialog').style.display, 'block');
  assert.match(runtime.window.location.href, /token=/);
});
