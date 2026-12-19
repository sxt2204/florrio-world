import assert from 'node:assert/strict';
import test from 'node:test';
import vm from 'node:vm';
import { installCdnFallback, useOriginAssets } from '../tools/client/cdn-fallback.mjs';

const cdn = 'https://static.example/game/v1/';

function browser({
  fetch = async () => new Response('ok'),
  blockedCookie = false,
  prefix = cdn,
} = {}) {
  const timers = new Map();
  const navigations = [];
  let now = 0;
  let sequence = 0;
  let changed;
  let intersected;
  function target(properties = {}) {
    const listeners = new Map();
    return Object.assign(
      {
        addEventListener(type, callback) {
          const callbacks = listeners.get(type) ?? [];
          callbacks.push(callback);
          listeners.set(type, callbacks);
        },
        emit(type, event = {}) {
          for (const callback of listeners.get(type) ?? []) callback(event);
        },
        querySelectorAll: () => [],
        nodeType: 1,
      },
      properties,
    );
  }
  const document = {
    documentElement: {},
    fonts: target(),
    set cookie(value) {
      if (blockedCookie) throw new Error('Cookies blocked');
      this.writtenCookie = value;
    },
  };
  const window = target({
    document,
    fetch,
    location: {
      href: 'https://game.example/mobs?other=1#map',
      replace(url) {
        navigations.push(url);
      },
    },
    setTimeout(callback, delay) {
      timers.set(++sequence, { callback, due: now + delay });
      return sequence;
    },
    clearTimeout(id) {
      timers.delete(id);
    },
  });
  vm.runInNewContext(`(${installCdnFallback.toString()})(${JSON.stringify(prefix)})`, {
    window,
    URL,
    Response,
    ReadableStream,
    AbortController,
    MutationObserver: class {
      constructor(callback) {
        changed = callback;
      }
      observe() {}
    },
    IntersectionObserver: class {
      constructor(callback) {
        intersected = callback;
      }
      observe() {}
      unobserve() {}
    },
  });
  return {
    window,
    document,
    timers,
    navigations,
    element: (tagName, file, properties = {}) =>
      target({
        tagName,
        [tagName === 'LINK' ? 'href' : 'src']: cdn + file,
        relList: { contains: (value) => value === 'stylesheet' },
        ...properties,
      }),
    insert(node) {
      changed([{ addedNodes: [node], type: 'childList' }]);
    },
    intersect(node) {
      intersected([{ target: node, isIntersecting: true }]);
    },
    tick(milliseconds) {
      now += milliseconds;
      for (const [id, timer] of [...timers]) {
        if (!timers.has(id) || timer.due > now) continue;
        timers.delete(id);
        timer.callback();
      }
    },
  };
}

test('only the explicit recovery flag or exact fallback cookie select origin assets', () => {
  for (const url of ['/?__world_cdn=off', '/admin.html?x=1&__world_cdn=off']) {
    assert.ok(useOriginAssets({ url, headers: {} }));
  }
  assert.ok(useOriginAssets({ url: '/', headers: { cookie: 'x=1; world_cdn_fallback=1; y=2' } }));
  for (const cookie of ['', 'world_cdn_fallback=10', 'other_world_cdn_fallback=1']) {
    assert.equal(useOriginAssets({ url: '/?x=__world_cdn=off', headers: { cookie } }), false);
  }
});

test('resource errors refresh once, retain navigation state and set a bounded fallback cookie', () => {
  const runtime = browser();
  const script = runtime.element('SCRIPT', 'client.js');
  runtime.window.emit('error', { target: script });
  runtime.window.emit('error', { target: script });
  assert.deepEqual(runtime.navigations, ['https://game.example/mobs?other=1&__world_cdn=off#map']);
  assert.match(runtime.document.writtenCookie, /Max-Age=300/);
  assert.match(runtime.document.writtenCookie, /Path=\/;.*SameSite=Lax/);
});

test('recovery remains bounded when cookies are blocked', () => {
  const runtime = browser({ blockedCookie: true });
  runtime.window.emit('error', { target: runtime.element('IMG', 'icon.svg') });
  assert.equal(runtime.navigations.length, 1);
  assert.match(runtime.navigations[0], /__world_cdn=off/);
});

test('script and stylesheet deadlines cover modules and clear when the resource loads', () => {
  for (const tag of ['SCRIPT', 'LINK']) {
    const runtime = browser();
    const element = runtime.element(tag, 'asset');
    runtime.insert(element);
    runtime.tick(9999);
    assert.equal(runtime.navigations.length, 0);
    runtime.tick(1);
    assert.equal(runtime.navigations.length, 1);

    const loaded = browser();
    const success = loaded.element(tag, 'ok');
    loaded.insert(success);
    success.emit('load');
    loaded.tick(60_000);
    assert.equal(loaded.navigations.length, 0);
    assert.equal(loaded.timers.size, 0);
  }
});

test('lazy icons start their timeout on visibility and detached map tiles are monitored', () => {
  const runtime = browser();
  const image = runtime.element('IMG', 'icon.svg', { loading: 'lazy' });
  runtime.insert(image);
  runtime.tick(60_000);
  assert.equal(runtime.navigations.length, 0);
  runtime.intersect(image);
  runtime.tick(10_000);
  assert.equal(runtime.navigations.length, 1);

  const detached = browser();
  detached.window.__worldCdnWatch(detached.element('IMG', 'static/tiles/test.svg'));
  detached.tick(10_000);
  assert.equal(detached.navigations.length, 1);
});

test('font errors and stalled font loads recover, completed font loads clear the deadline', () => {
  for (const fail of ['loadingerror', 'timeout']) {
    const runtime = browser();
    runtime.document.fonts.emit('loading');
    if (fail === 'loadingerror') runtime.document.fonts.emit(fail);
    else runtime.tick(10_000);
    assert.equal(runtime.navigations.length, 1);
  }
  const runtime = browser();
  runtime.document.fonts.emit('loading');
  runtime.document.fonts.emit('loadingdone');
  runtime.tick(60_000);
  assert.equal(runtime.navigations.length, 0);
});

test('CDN HTTP and network errors recover while account API and unrelated failures do not', async () => {
  for (const fetch of [
    async () => new Response('unavailable', { status: 503 }),
    async () => {
      throw new Error('CDN disconnected');
    },
  ]) {
    const runtime = browser({ fetch });
    await assert.rejects(runtime.window.fetch(cdn + 'client.wasm'));
    assert.equal(runtime.navigations.length, 1);
    assert.equal(runtime.timers.size, 0);
  }
  const runtime = browser({
    fetch: async () => {
      throw new Error('API unavailable');
    },
  });
  await assert.rejects(runtime.window.fetch('/world/accounts/policy'));
  runtime.window.emit('error', { target: { src: 'https://other.example/icon.png' } });
  runtime.window.emit('error', { target: { src: cdn.replace('/v1/', '/v10/') + 'icon.png' } });
  runtime.tick(60_000);
  assert.equal(runtime.navigations.length, 0);
});

test('CDN connection timeout aborts the request and caller aborts never trip recovery', async () => {
  const fetch = (_input, { signal }) =>
    new Promise((_resolve, reject) => {
      if (signal.aborted) reject(signal.reason);
      else signal.addEventListener('abort', () => reject(signal.reason));
    });
  const runtime = browser({ fetch });
  const pending = assert.rejects(runtime.window.fetch(cdn + 'client.wasm'));
  runtime.tick(10_000);
  await pending;
  assert.equal(runtime.navigations.length, 1);
  assert.equal(runtime.timers.size, 0);

  const cancelled = browser({ fetch });
  const controller = new AbortController();
  const aborted = assert.rejects(
    cancelled.window.fetch(cdn + 'client.wasm', {
      signal: controller.signal,
    }),
  );
  controller.abort();
  await aborted;
  cancelled.tick(60_000);
  assert.equal(cancelled.navigations.length, 0);
  assert.equal(cancelled.timers.size, 0);
});

test('same-origin CDN prefixes never turn account or discovery errors into CDN recovery', async () => {
  const calls = [];
  const runtime = browser({
    prefix: 'https://game.example/',
    fetch: async (...args) => {
      calls.push(args);
      throw new Error('API unavailable');
    },
  });
  for (const path of ['/world/accounts/policy', '/world/discovery/server/world-map-0']) {
    await assert.rejects(runtime.window.fetch(path));
  }
  assert.equal(calls.length, 2);
  assert.equal(runtime.timers.size, 0);
  assert.equal(runtime.navigations.length, 0);
});

test('consumer cancellation releases the stream and never schedules recovery', async () => {
  let cancelled = false;
  const runtime = browser({
    fetch: async () =>
      new Response(
        new ReadableStream({
          cancel() {
            cancelled = true;
          },
        }),
      ),
  });
  const response = await runtime.window.fetch(cdn + 'client.wasm');
  await response.body.cancel();
  runtime.tick(60_000);
  assert.equal(cancelled, true);
  assert.equal(runtime.timers.size, 0);
  assert.equal(runtime.navigations.length, 0);
});

test('streaming downloads retain MIME, progress resets idle timeout, and completion clears timers', async () => {
  let input;
  const runtime = browser({
    fetch: async () =>
      new Response(
        new ReadableStream({
          start(controller) {
            input = controller;
          },
        }),
        { headers: { 'Content-Type': 'application/wasm', 'Content-Length': '3' } },
      ),
  });
  const response = await runtime.window.fetch(cdn + 'client.wasm');
  assert.equal(response.headers.get('content-type'), 'application/wasm');
  const reader = response.body.getReader();
  for (let i = 0; i < 3; i++) {
    runtime.tick(9000);
    input.enqueue(new Uint8Array([i]));
    assert.equal((await reader.read()).value[0], i);
    assert.equal(runtime.navigations.length, 0);
  }
  input.close();
  assert.equal((await reader.read()).done, true);
  runtime.tick(60_000);
  assert.equal(runtime.navigations.length, 0);
  assert.equal(runtime.timers.size, 0);
});

test('a stalled or broken partial body recovers and slow trickles are capped at sixty seconds', async () => {
  for (const failure of ['idle', 'error', 'trickle']) {
    let input;
    const runtime = browser({
      fetch: async () =>
        new Response(
          new ReadableStream({
            start(controller) {
              input = controller;
            },
          }),
        ),
    });
    const reader = (await runtime.window.fetch(cdn + 'client.wasm')).body.getReader();
    input.enqueue(new Uint8Array([1]));
    await reader.read();
    if (failure === 'error') {
      input.error(new Error('Connection reset'));
      await assert.rejects(reader.read());
    } else if (failure === 'trickle') {
      for (let i = 0; i < 6; i++) {
        runtime.tick(9000);
        input.enqueue(new Uint8Array([1]));
        await reader.read();
      }
      runtime.tick(6000);
    } else runtime.tick(10_000);
    assert.equal(runtime.navigations.length, 1, failure);
    if (failure !== 'error') await reader.cancel();
    assert.equal(runtime.timers.size, 0);
  }
});
