// A version-bound network bridge adaptation. The archived files stay immutable.
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { mkdir, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export { buildHash } from './protocol.mjs';
import { buildHash } from './protocol.mjs';
export const bridgeIds = Object.freeze({ websocketConstruct: 4561484, websocketClose: 4562237 });
const originalSha256 = 'd3a7f7633907b6e86a19f1c36924ce6c4d106b8497cf7180b888ae956d3cacc2';
const originalBytes = 133698;
const snapshot = new URL('../../reference/c9b02d71/client.js', import.meta.url);
const sha256 = (value) => createHash('sha256').update(value).digest('hex');
const edits = [
  {
    id: 'http-discovery-url',
    before: 'var n=y(h),q=a+112,t=y(q);',
    after: 'var n=window.__worldLocal.http(y(h)),q=a+112,t=y(q);',
    purpose: 'Rewrite only recovered discovery URLs before the original XMLHttpRequest.open.',
  },
  {
    id: 'websocket-url-before-validation',
    before: `${bridgeIds.websocketConstruct}:a=>{a=y(a);var b=new WebSocket(a);`,
    after: `${bridgeIds.websocketConstruct}:a=>{a=window.__worldLocal.socket(y(a));var b=new WebSocket(a);`,
    purpose:
      'Map the socket URL before construction and preserve the original hostname comparison.',
  },
];

export function adaptClient({ source = readFileSync(snapshot) } = {}) {
  const bytes = Buffer.isBuffer(source) ? source : Buffer.from(source);
  if (bytes.length !== originalBytes || sha256(bytes) !== originalSha256) {
    throw new Error(`Unsupported client build; expected ${buildHash} (${originalSha256})`);
  }
  let derived = bytes.toString('utf8');
  const changes = [];
  for (const edit of edits) {
    const offset = derived.indexOf(edit.before);
    if (offset < 0 || derived.indexOf(edit.before, offset + edit.before.length) !== -1) {
      throw new Error(`Expected exactly one bridge match: ${edit.id}`);
    }
    const sourceOffset = bytes.indexOf(edit.before);
    changes.push({ ...edit, expectedMatches: 1, matches: 1, sourceUtf8Offset: sourceOffset });
    derived = derived.slice(0, offset) + edit.after + derived.slice(offset + edit.before.length);
  }
  return {
    source: derived,
    audit: {
      schemaVersion: 1,
      buildHash,
      kind: 'network-compatibility-only',
      original: {
        path: 'reference/c9b02d71/client.js',
        bytes: bytes.length,
        sha256: originalSha256,
      },
      derived: { bytes: Buffer.byteLength(derived), sha256: sha256(derived) },
      wasm: {
        changed: false,
        sha256: 'e6378379734262f2f264a5174fb98682aad96ae79ee98b687af23cd353e4b079',
      },
      changes,
      requiredCompanion: 'web/local.js',
      limitations: ['This adaptation does not implement or bypass any gameplay decoder.'],
    },
  };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const output = path.resolve(process.argv[2] || 'build/runtime');
  const { source, audit } = adaptClient();
  await mkdir(output, { recursive: true });
  await writeFile(path.join(output, 'client.js'), source);
  await writeFile(
    path.join(output, 'client-adaptations.json'),
    JSON.stringify(audit, null, 2) + '\n',
  );
  console.log(`Adapted ${buildHash}: ${audit.derived.sha256}`);
}
