import assert from 'node:assert/strict';
import { once } from 'node:events';
import net from 'node:net';
import test from 'node:test';
import { createNetworkFixture } from './network-fixture.mjs';

async function harness(t, options) {
  const fixture = createNetworkFixture(options);
  const sockets = new Set();
  const track = (socket) => {
    sockets.add(socket);
    socket.once('close', () => sockets.delete(socket));
    socket.on('error', () => {});
    return socket;
  };
  const echo = net.createServer({ allowHalfOpen: true }, (socket) => track(socket).pipe(socket));
  echo.listen(0, '127.0.0.1');
  await once(echo, 'listening');
  const proxy = net.createServer({ allowHalfOpen: true }, (client) => {
    track(client).pause();
    const upstream = track(net.connect(echo.address().port, '127.0.0.1', () => {
      fixture.pipe(client, upstream);
    }));
  });
  proxy.listen(0, '127.0.0.1');
  await once(proxy, 'listening');
  t.after(async () => {
    fixture.close();
    for (const socket of sockets) socket.destroy();
    await Promise.all([new Promise((resolve) => proxy.close(resolve)),
      new Promise((resolve) => echo.close(resolve))]);
  });
  const client = track(net.connect(proxy.address().port, '127.0.0.1'));
  await once(client, 'connect');
  for (let i = 0; i < 100 && fixture.snapshot().active === 0; ++i)
    await new Promise((resolve) => setTimeout(resolve, 2));
  assert.equal(fixture.snapshot().active, 1);
  return { fixture, client };
}

function received(socket, length) {
  return new Promise((resolve, reject) => {
    const chunks = [];
    let size = 0;
    const timeout = setTimeout(() => reject(new Error('Transport fixture receive timeout')), 3000);
    const close = () => {
      clearTimeout(timeout);
      socket.off('data', data);
    };
    const data = (chunk) => {
      chunks.push(chunk);
      size += chunk.length;
      if (size >= length) {
        close();
        resolve(Buffer.concat(chunks));
      }
    };
    socket.on('data', data);
    socket.once('close', () => {
      close();
      if (size < length) reject(new Error('Connection reset before expected bytes'));
    });
  });
}

test('real TCP bytes survive bidirectional delay, deterministic jitter and rate limiting', async (t) => {
  const { fixture, client } = await harness(t, {});
  fixture.set({ latencyMs: 4, jitterMs: 2, bytesPerSecond: 64000, fragmentBytes: 128 });
  const payload = Buffer.from(Array.from({ length: 2048 }, (_, index) => index & 255));
  const output = received(client, payload.length);
  const start = performance.now();
  client.write(payload);
  assert.deepEqual(await output, payload);
  assert.ok(performance.now() - start >= 40, 'rate limit must affect the actual TCP path');
  const stats = fixture.snapshot();
  for (const direction of ['clientToServer', 'serverToClient']) {
    assert.equal(stats[direction].bytesIn, payload.length);
    assert.equal(stats[direction].bytesOut, payload.length);
    assert.ok(stats[direction].fragments > 1);
    assert.ok(stats[direction].peakQueuedBytes <= stats.config[direction].maxQueuedBytes);
  }
  assert.equal(stats.resets, 0);
  fixture.set({ latencyMs: 0, jitterMs: 0, bytesPerSecond: 0 });
  const second = received(client, payload.length);
  client.write(payload);
  assert.deepEqual(await second, payload, 'an existing stream must adopt the new parameters');
});

test('a hard queue limit resets both sockets and records bounded saturation', async (t) => {
  const { fixture, client } = await harness(t, { bytesPerSecond: 1, maxQueuedBytes: 256 });
  const closed = once(client, 'close');
  client.write(Buffer.alloc(4096, 13));
  await closed;
  const stats = fixture.snapshot();
  assert.equal(stats.active, 0);
  assert.equal(stats.resets, 1);
  assert.equal(stats.saturations, 1);
  assert.ok(stats.clientToServer.discardedBytes > 0);
  assert.ok(stats.clientToServer.peakQueuedBytes <= 256);
  assert.equal(stats.clientToServer.queuedBytes, 0);
});

test('forced TCP loss clears delayed work and dynamic per-direction settings stay isolated', async (t) => {
  const { fixture, client } = await harness(t, { latencyMs: 500 });
  fixture.set({ serverToClient: { bytesPerSecond: 20 } });
  assert.equal(fixture.snapshot().config.clientToServer.bytesPerSecond, 0);
  assert.equal(fixture.snapshot().config.serverToClient.bytesPerSecond, 20);
  client.write(Buffer.alloc(100, 3));
  await new Promise((resolve) => setTimeout(resolve, 10));
  const closed = once(client, 'close');
  fixture.reset('forced-loss');
  await closed;
  const stats = fixture.snapshot();
  assert.equal(stats.active, 0);
  assert.equal(stats.resets, 1);
  assert.equal(stats.forcedResets, 1);
  assert.equal(stats.clientToServer.queuedBytes, 0);
  assert.equal(stats.serverToClient.queuedBytes, 0);
  assert.throws(() => fixture.set({ maxQueuedBytes: 0 }), /Invalid/);
  assert.throws(() => fixture.set({ inventedOption: 5 }), /Invalid/);
});
