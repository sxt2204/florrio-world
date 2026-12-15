import { createHash } from 'node:crypto';
import { execFile } from 'node:child_process';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { promisify } from 'node:util';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('../../', import.meta.url));
const directory = path.join(root, 'web/assets/catalog');
const source = 'reference/wiki/en/meta/Game_files.md';
const wiki = await readFile(path.join(root, source), 'utf8');
const catalog = JSON.parse(await readFile(path.join(root, 'data/catalog/catalog.json'), 'utf8'));
const snapshot = JSON.parse(await readFile(path.join(root, 'reference/client-manifest.json'), 'utf8'));
const mapsSource = `${snapshot.snapshotDirectory}/embedded/i18n/zh_CN/maps.txt`;
const translations = await readFile(path.join(root, mapsSource), 'utf8');
const mapNames = Object.fromEntries(translations.split(/\r?\n/).flatMap((line) => {
  const match = /^Maps\/(.+)\/Name=(.*)$/.exec(line);
  return match ? [[match[1], match[2]]] : [];
}));
const urls = [...new Set([
  ...wiki.match(/https:\/\/florr\.io\/(?:petals|mobs)\/[0-9_]+\.svg/g),
  ...['petals', 'mobs'].flatMap((group) =>
    catalog[group].map(({ id }) => `https://florr.io/${group}/${id}.svg`)),
])].sort();
const run = promisify(execFile);
const files = [];
const unavailable = [];
let next = 0;
await Promise.all(Array.from({ length: 6 }, async () => {
  while (next < urls.length) {
    const url = urls[next++];
    const relative = new URL(url).pathname.slice(1);
    const destination = path.join(directory, relative);
    let bytes;
    try {
      bytes = await readFile(destination);
    } catch {
      if (process.argv.includes('--offline')) {
        unavailable.push(relative);
        continue;
      }
      try {
        ({ stdout: bytes } = await run('curl', ['-fLsS', '--retry', '2', '--max-time', '40', url], {
          encoding: 'buffer',
          maxBuffer: 4 * 1024 * 1024,
        }));
      } catch (error) {
        if (!error.stderr?.toString().includes('returned error: 404')) throw error;
        unavailable.push(relative);
        continue;
      }
      if (!bytes.toString('utf8').startsWith('<svg')) throw new Error(`Invalid SVG: ${url}`);
      await mkdir(path.dirname(destination), { recursive: true });
      await writeFile(destination, bytes);
    }
    files.push({
      path: relative,
      url,
      bytes: bytes.length,
      sha256: createHash('sha256').update(bytes).digest('hex'),
    });
  }
}));
files.sort((a, b) => a.path.localeCompare(b.path));
await writeFile(path.join(directory, 'manifest.json'), JSON.stringify({
  source,
  mapsSource,
  mapNames,
  files,
  unavailable: unavailable.sort(),
}, null, 2) + '\n');
console.log(`Archived ${files.length} original game icons in web/assets/catalog`);
