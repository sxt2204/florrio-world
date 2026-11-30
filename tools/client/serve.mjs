// Static resource preview only. Game HTTP/WebSocket services are not implemented.
import http from 'node:http';
import path from 'node:path';
import { readFile } from 'node:fs/promises';
import { root, verifyReference } from './verify.mjs';

const manifest = await verifyReference();
const port = Number(process.env.WORLD_PREVIEW_PORT || 8490);
if (!Number.isInteger(port) || port < 0 || port > 65535) throw new Error('Invalid WORLD_PREVIEW_PORT');
const resources = new Map(manifest.files.filter(f => f.serveAt).map(f => [f.serveAt, f]));
resources.set('/', { path: 'web/index.html', contentType: 'text/html; charset=utf-8' });
const csp = "default-src 'self'; script-src 'self' 'unsafe-inline' 'wasm-unsafe-eval'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; font-src 'self'; connect-src 'self'; frame-src 'none'; object-src 'none'; base-uri 'self'";
const server = http.createServer(async (request, response) => {
  let route;
  try { route = new URL(request.url, 'http://localhost').pathname; }
  catch { response.writeHead(400).end(); return; }
  if (!['GET', 'HEAD'].includes(request.method)) { response.writeHead(405).end(); return; }
  const resource = resources.get(route);
  if (!resource) { response.writeHead(404).end('No game backend is implemented.'); return; }
  try {
    const body = await readFile(path.join(root, resource.path));
    response.writeHead(200, {
      'Content-Type': resource.contentType,
      'Content-Length': body.length,
      'Cache-Control': 'no-store',
      'Content-Security-Policy': csp,
      'X-Content-Type-Options': 'nosniff',
    });
    response.end(request.method === 'HEAD' ? undefined : body);
  } catch {
    response.writeHead(500).end('Missing preview resource');
  }
});
server.on('upgrade', (_request, socket) => socket.end('HTTP/1.1 503 Service Unavailable\r\nConnection: close\r\n\r\n'));
server.listen(port, '127.0.0.1', () => {
  console.log(`Original client resource preview: http://localhost:${server.address().port}/`);
  console.log('Preview reaches the original login screen. Local game services are planned in goals/.');
});
