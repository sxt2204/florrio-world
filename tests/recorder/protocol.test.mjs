import assert from 'node:assert/strict';
import test from 'node:test';
import vm from 'node:vm';
import { webcrypto } from 'node:crypto';
import { allowedUrl, networkRecord, settings, WS_METHODS } from '../../tools/recorder-extension/protocol.js';
import { tarHeader } from '../../tools/recorder-extension/export.js';
import { installSendObserver } from '../../tools/recorder-extension/send-observer.js';

test('capture is restricted to HTTPS florr.io hosts', () => {
  for (const url of ['https://florr.io/', 'https://www.florr.io/play']) assert.equal(allowedUrl(url), true);
  for (const url of ['http://florr.io/', 'https://florr.io.example.org', 'https://evilflorr.io', 'file:///florr.io', 'invalid']) {
    assert.equal(allowedUrl(url), false);
  }
});

test('preserves text, binary bytes, CDP metadata and per-worker connection identity', () => {
  const text = { requestId: '1', timestamp: 12, response: { opcode: 1, mask: true, payloadData: '花瓣🌻' } };
  const sent = networkRecord({ sessionId: 'worker-a' }, 'Network.webSocketFrameSent', text, 1000);
  assert.equal(sent.connection, 'worker-a:1');
  assert.equal(sent.direction, 'client-to-server');
  assert.equal(sent.encoding, 'utf8');
  assert.equal(sent.byteLength, Buffer.byteLength('花瓣🌻'));
  assert.deepEqual(sent.params, text);
  const data = Buffer.from([0, 127, 128, 255, 0]);
  const binary = networkRecord({}, 'Network.webSocketFrameReceived', {
    requestId: '1', timestamp: 13, response: { opcode: 2, mask: false, payloadData: data.toString('base64') },
  });
  assert.equal(binary.connection, 'page:1');
  assert.equal(binary.encoding, 'base64');
  assert.equal(binary.byteLength, data.length);
  assert.deepEqual(Buffer.from(binary.params.response.payloadData, binary.encoding), data);
  assert.equal(binary.direction, 'server-to-client');
  assert.ok(WS_METHODS.has('Network.webSocketClosed'));
  assert.ok(WS_METHODS.has('Network.webSocketWillSendHandshakeRequest'));
});

test('rejects invalid recorder configuration', () => {
  assert.equal(settings().fps, 30);
  assert.equal(settings({ fps: 60 }).fps, 60);
  for (const fps of [-1, 0, NaN, Infinity, 61]) assert.throws(() => settings({ fps }));
  assert.throws(() => settings({ videoBitsPerSecond: 999999999 }));
});

test('USTAR headers contain exact sizes and a valid checksum', () => {
  const header = tarHeader('canvas/example.webm', 123456, 1700000000000);
  const field = (start, length) => Buffer.from(header.slice(start, start + length)).toString().replace(/\0.*$/s, '');
  assert.equal(field(0, 100), 'canvas/example.webm');
  assert.equal(parseInt(field(124, 12), 8), 123456);
  assert.equal(parseInt(field(136, 12), 8), 1700000000);
  const checksum = parseInt(field(148, 8), 8);
  const copy = header.slice(); copy.fill(32, 148, 156);
  assert.equal(checksum, copy.reduce((sum, byte) => sum + byte, 0));
  assert.throws(() => tarHeader('x'.repeat(101), 0, 0));
});

test('API observer preserves native calls and snapshots subviews and immutable Blob bytes', async () => {
  const nativeCalls = [], evidence = [];
  class Socket {
    constructor(url) { this.url = url; }
    send(data) {
      if (data === 'throw') throw new Error('native rejection');
      nativeCalls.push(data);
      return 42;
    }
  }
  const context = vm.createContext({
    WebSocket: Socket, Blob, ArrayBuffer, Uint8Array, TextEncoder, performance,
    crypto: webcrypto, btoa, clearTimeout, setTimeout, capture: value => evidence.push(JSON.parse(value)),
  });
  vm.runInContext(`(${installSendObserver.toString()})('capture')`, context);
  const socket = vm.runInContext("new WebSocket('wss://florr.io/test')", context);
  const bytes = new Uint8Array([1,2,3,4]);
  assert.equal(socket.send(bytes.subarray(1, 3)), 42);
  bytes.fill(9);
  assert.equal(socket.send(new Blob([new Uint8Array([255,0,128])])), 42);
  assert.throws(() => socket.send('throw'), /native rejection/);
  await context.captureFlush();
  const sends = evidence.filter(e => e.kind === 'websocket-api-send');
  assert.equal(nativeCalls.length, 2);
  assert.deepEqual(sends.map(e => e.sendOrdinal), [1,2]);
  assert.deepEqual(Buffer.from(sends[0].payloadData, 'base64'), Buffer.from([2,3]));
  assert.deepEqual(Buffer.from(sends[1].payloadData, 'base64'), Buffer.from([255,0,128]));
  assert.ok(socket instanceof Socket);
});
