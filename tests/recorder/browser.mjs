import assert from 'node:assert/strict';
import { createServer } from 'node:https';
import { createHash } from 'node:crypto';
import { mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { setTimeout as delay } from 'node:timers/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { chromium } from 'playwright-core';

const root = fileURLToPath(new URL('../../', import.meta.url));
const extensionPath = path.join(root, 'tools/recorder-extension');
async function waitUntil(predicate, timeout = 15000) {
  const deadline = Date.now() + timeout;
  while (Date.now() < deadline) {
    if (await predicate()) return;
    await delay(50);
  }
  throw new Error('Timed out waiting for asynchronous recorder state');
}
const temporary = await mkdtemp(path.join(tmpdir(), 'florrio-recorder-test-'));
execFileSync('openssl', ['req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
  '-subj', '/CN=florr.io', '-keyout', path.join(temporary, 'key.pem'),
  '-out', path.join(temporary, 'cert.pem')], { stdio: 'ignore' });
const sockets = new Set();
const server = createServer({
  key: await readFile(path.join(temporary, 'key.pem')),
  cert: await readFile(path.join(temporary, 'cert.pem')),
}, (request, response) => {
  response.setHeader('Content-Type', request.url === '/worker.js' ? 'text/javascript; charset=utf-8' : 'text/html; charset=utf-8');
  response.end(request.url === '/worker.js'
    ? `const s = new WebSocket('${ws}/worker'); s.onopen = () => s.send(new Uint8Array([42,0,255]));`
    : html);
});
const echoLog = [];
// Small real RFC 6455 echo server: text, ArrayBuffer and Blob take the browser's real network path.
server.on('upgrade', (request, socket) => {
  sockets.add(socket);
  socket.on('error', () => {}); // Reload intentionally resets the preceding document's socket.
  socket.on('close', () => sockets.delete(socket));
  const accept = createHash('sha1').update(request.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
  socket.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
  let pending = Buffer.alloc(0);
  socket.on('data', data => {
    pending = Buffer.concat([pending, data]);
    while (pending.length >= 6) {
      const opcode = pending[0] & 15;
      const length = pending[1] & 127;
      if (length >= 126) throw new Error('Fixture only uses small frames');
      if (pending.length < length + 6) return;
      const mask = pending.subarray(2, 6);
      const payload = Buffer.from(pending.subarray(6, 6 + length));
      for (let i = 0; i < length; i++) payload[i] ^= mask[i % 4];
      pending = pending.subarray(6 + length);
      if (opcode === 8) { socket.end(Buffer.from([0x88, 0])); return; }
      echoLog.push({ url: request.url, opcode, payload: [...payload] });
      socket.write(Buffer.concat([Buffer.from([0x80 | opcode, length]), payload]));
    }
  });
});
await new Promise((resolve, reject) => { server.once('error', reject); server.listen(0, '127.0.0.1', resolve); });
const gameOrigin = `https://florr.io:${server.address().port}`;
const ws = `wss://florr.io:${server.address().port}`;
const html = `<!doctype html><html><body><canvas id="canvas" width="320" height="180"></canvas><script>
const canvas = document.querySelector('canvas'), ctx = canvas.getContext('2d');
let n = 0;
setInterval(() => { ctx.fillStyle = n++ % 2 ? '#fc3155' : '#247fe3'; ctx.fillRect(0, 0, canvas.width, canvas.height); ctx.fillStyle = 'white'; ctx.fillText('fixture ' + n, 20, 30); }, 40);
const socket = window.socket = new WebSocket('${ws}/page'); socket.binaryType = 'arraybuffer';
socket.onopen = () => { socket.send('花瓣🌻'); socket.send(new Uint8Array([0,127,128,255])); socket.send(new Blob([new Uint8Array([9,8,7,0])])); };
const worker = new Worker('/worker.js');
<\/script></body></html>`;
let context, browser, chromeProcess;
try {
  const profile = path.join(temporary, 'profile');
  chromeProcess = spawn(process.env.WORLD_BROWSER || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', [
    '--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`,
    '--enable-unsafe-extension-debugging', '--ignore-certificate-errors',
    '--disable-background-timer-throttling', '--disable-renderer-backgrounding',
    '--no-first-run', '--no-default-browser-check', '--disable-background-networking',
    '--no-proxy-server', '--host-resolver-rules=MAP florr.io 127.0.0.1, MAP * ~NOTFOUND, EXCLUDE localhost, EXCLUDE 127.0.0.1',
    'about:blank',
  ], { stdio: 'ignore' });
  let endpoint;
  for (let i = 0; i < 200; i++) {
    try {
      const [port, socketPath] = (await readFile(path.join(profile, 'DevToolsActivePort'), 'utf8')).trim().split('\n');
      if (port && socketPath) { endpoint = `ws://127.0.0.1:${port}${socketPath}`; break; }
    }
    catch { await delay(50); }
  }
  if (!endpoint) throw new Error('Temporary Chrome did not start');
  browser = await chromium.connectOverCDP(endpoint);
  context = browser.contexts()[0];
  const external = [];
  // Chrome 137+ removed --load-extension from branded Chrome; use its extension testing API.
  const browserCDP = await browser.newBrowserCDPSession();
  const { id } = await browserCDP.send('Extensions.loadUnpacked', { path: extensionPath });
  const extensionURL = `chrome-extension://${id}`;
  const game = await context.newPage();
  game.on('request', request => { if (!request.url().startsWith(gameOrigin + '/')) external.push(request.url()); });
  game.on('console', message => { if (message.type() === 'error') console.error('fixture:', message.text()); });
  await game.goto(gameOrigin + '/');
  const ui = await context.newPage();
  await ui.goto(`${extensionURL}/ui.html`);
  const errors = [];
  ui.on('pageerror', error => errors.push(error.message));
  const rpc = message => ui.evaluate(async value => {
    const result = await chrome.runtime.sendMessage(value);
    if (!result.ok) throw new Error(result.error);
    return result;
  }, message);
  const tabId = await ui.evaluate(async () => (await chrome.tabs.query({ url: 'https://florr.io/*' }))[0].id);
  await ui.waitForFunction(id => document.querySelector('#game-tab').value === String(id) && !document.querySelector('#start').disabled, tabId);
  await ui.locator('#fps').selectOption('15');
  const reloaded = game.waitForEvent('framenavigated', { predicate: frame => frame === game.mainFrame() });
  await ui.getByRole('button', { name: '开始录制并刷新游戏' }).click();
  await waitUntil(async () => (await rpc({ type: 'status' })).active.length === 1);
  const sessionId = (await rpc({ type: 'status' })).active[0].id;
  await reloaded;
  await game.waitForLoadState();
  await game.bringToFront();
  await game.waitForFunction(() => window.socket?.readyState === WebSocket.OPEN);
  // Cross the database/export paging boundary and verify every packet in a burst.
  await game.evaluate(() => {
    for (let i = 0; i < 240; i++) window.socket.send(new Uint8Array([101, i, 0, 255]));
  });
  await game.waitForTimeout(2600);
  await rpc({ type: 'marker', sessionId, text: 'fixture: resize next' });
  await game.evaluate(() => { document.querySelector('canvas').width = 400; });
  await game.waitForTimeout(1800);
  await ui.getByRole('button', { name: '停止并保存' }).click();
  await waitUntil(() => ui.evaluate(async id => (await (await import('./database.js')).getSession(id)).status === 'stopped', sessionId));
  const result = await ui.evaluate(async id => {
    const db = await import('./database.js');
    const events = [];
    for await (const event of db.records(id)) events.push(event);
    const session = await db.getSession(id);
    const { exportRecording } = await import('./export.js');
    const parts = [];
    await exportRecording(id, { write: async data => parts.push(data) });
    const blob = new Blob(parts);
    globalThis.testExport = blob;
    return { session, events, tar: [...new Uint8Array(await blob.arrayBuffer())] };
  }, sessionId);
  assert.equal(result.session.status, 'stopped');
  assert.equal(result.session.warningCount, 0, JSON.stringify(result.events.filter(e => ['error','gap'].includes(e.kind))));
  const frames = result.events.filter(e => e.kind === 'websocket' && e.direction);
  assert.equal(frames.length, 488);
  assert.ok(frames.some(e => e.target !== 'page'), 'Worker frames must be captured');
  for (const direction of ['client-to-server', 'server-to-client']) {
    const captured = frames.filter(e => e.direction === direction);
    assert.ok(captured.some(e => e.encoding === 'utf8' && e.params.response.payloadData === '花瓣🌻'));
    const binaryPayloads = direction === 'client-to-server'
      ? [[0,127,128,255], [42,0,255]] // CDP can omit outgoing Blob bytes; API evidence below must contain them.
      : [[0,127,128,255], [9,8,7,0], [42,0,255]];
    for (const bytes of binaryPayloads) {
      assert.ok(captured.some(e => e.encoding === 'base64' && Buffer.from(e.params.response.payloadData, 'base64').equals(Buffer.from(bytes))), JSON.stringify({ direction, expected: bytes, captured }));
    }
  }
  for (let i = 0; i < 240; i++) for (const direction of ['client-to-server', 'server-to-client']) {
    assert.ok(frames.some(e => e.direction === direction && e.encoding === 'base64' &&
      Buffer.from(e.params.response.payloadData, 'base64').equals(Buffer.from([101,i,0,255]))));
  }
  const api = result.events.filter(e => e.kind === 'websocket-api-send');
  assert.equal(api.length, 244);
  assert.equal(result.session.apiMessageCount, 244);
  assert.ok(api.some(e => e.dataType === 'Blob' && Buffer.from(e.payloadData, 'base64').equals(Buffer.from([9,8,7,0]))));
  for (const payload of [Buffer.from('花瓣🌻'), Buffer.from([0,127,128,255]), Buffer.from([9,8,7,0]), Buffer.from([42,0,255])]) {
    assert.ok(api.some(e => Buffer.from(e.payloadData, 'base64').equals(payload)), JSON.stringify(api));
  }
  assert.ok(result.events.some(e => e.method === 'Network.webSocketWillSendHandshakeRequest'));
  assert.ok(result.events.some(e => e.method === 'Network.webSocketHandshakeResponseReceived'));
  assert.ok(result.events.some(e => e.kind === 'marker' && e.text === 'fixture: resize next'));
  assert.ok(result.events.some(e => e.kind === 'canvas-resize'));
  assert.deepEqual(result.events.map(e => e.sequence), Array.from({ length: result.events.length }, (_, i) => i + 1));
  const videos = Object.values(result.session.videos);
  assert.ok(videos.length >= 2);
  assert.ok(videos.every(video => video.complete && video.chunks > 0 && video.bytes > 0));
  // Inspect actual exported TAR, then decode WebM in the browser (not just a nonempty blob).
  const archive = Buffer.from(result.tar);
  const files = new Map();
  for (let offset = 0; archive[offset];) {
    const name = archive.subarray(offset, offset + 100).toString().replace(/\0.*$/s, '');
    const size = parseInt(archive.subarray(offset + 124, offset + 136).toString(), 8);
    files.set(name, archive.subarray(offset + 512, offset + 512 + size));
    offset += 512 + Math.ceil(size / 512) * 512;
  }
  assert.deepEqual(JSON.parse(files.get('metadata.json')), result.session);
  assert.equal(files.get('events.ndjson').toString().trim().split('\n').length, result.events.length);
  for (const video of videos) {
    const data = files.get(video.file);
    assert.equal(data.length, video.bytes);
    assert.equal(data.subarray(0, 4).toString('hex'), '1a45dfa3');
    const decoded = await ui.evaluate(async base64 => {
      const blob = new Blob([Uint8Array.from(atob(base64), c => c.charCodeAt(0))], { type: 'video/webm' });
      const video = document.createElement('video');
      const url = URL.createObjectURL(blob);
      video.src = url;
      try {
        await new Promise((resolve, reject) => { video.onloadeddata = resolve; video.onerror = () => reject(new Error('WebM cannot decode')); });
        await new Promise(resolve => { video.onseeked = resolve; video.currentTime = 0.3; });
        const canvas = document.createElement('canvas');
        canvas.width = video.videoWidth; canvas.height = video.videoHeight;
        const ctx = canvas.getContext('2d'); ctx.drawImage(video, 0, 0);
        return { width: video.videoWidth, pixel: [...ctx.getImageData(100, 100, 1, 1).data] };
      } finally { URL.revokeObjectURL(url); }
    }, data.toString('base64'));
    assert.equal(decoded.width, video.width);
    assert.ok(decoded.pixel[0] > 100 || decoded.pixel[2] > 100, `Video must contain the drawn pixels: ${decoded.pixel}`);
  }
  // Tab close must leave a recoverable interrupted session, with committed packets intact.
  const second = await rpc({ type: 'start', tabId, settings: { fps: 15 } });
  await game.waitForTimeout(1800);
  await game.close();
  await waitUntil(() => ui.evaluate(async id => {
    const db = await import('./database.js');
    return (await db.getSession(id)).status === 'interrupted';
  }, second.id));
  const interrupted = await ui.evaluate(async id => (await import('./database.js')).getSession(id), second.id);
  assert.ok(interrupted.frameCount >= 8);
  // Opt-in automatic recording must start a newly opened game and survive a popup closing.
  await ui.evaluate(() => chrome.storage.local.set({ autoRecord: true }));
  const autoGame = await context.newPage();
  await autoGame.goto(gameOrigin + '/');
  await waitUntil(async () => (await rpc({ type: 'status' })).active.length === 1);
  const automatic = (await rpc({ type: 'status' })).active[0];
  await autoGame.bringToFront();
  await autoGame.waitForTimeout(1800);
  await rpc({ type: 'stop', sessionId: automatic.id });
  await autoGame.waitForTimeout(300);
  assert.equal((await rpc({ type: 'status' })).active.length, 0, 'Manual stop must not auto-restart');
  await autoGame.close();
  assert.deepEqual(external, []);
  assert.deepEqual(errors, []);
  const report = { passed: true, frames: frames.length, apiMessages: api.length, videos: videos.length, tarBytes: archive.length, interrupted: interrupted.status, automatic: true };
  const output = path.join(root, 'reports/local/recorder');
  await mkdir(output, { recursive: true });
  await writeFile(path.join(output, 'fixture-recording.tar'), archive);
  await writeFile(path.join(output, 'report.json'), JSON.stringify(report, null, 2) + '\n');
  await ui.getByRole('button', { name: '刷新', exact: true }).click();
  await ui.screenshot({ path: path.join(output, 'manager.png'), fullPage: true });
  console.log(JSON.stringify(report));
} finally {
  await browser?.close();
  if (chromeProcess && chromeProcess.exitCode === null && chromeProcess.signalCode === null) {
    const exited = once(chromeProcess, 'exit');
    chromeProcess.kill();
    await exited;
  }
  for (const socket of sockets) socket.destroy();
  await new Promise(resolve => server.close(resolve));
  await rm(temporary, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
}
