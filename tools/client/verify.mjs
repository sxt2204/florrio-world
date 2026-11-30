import { createHash } from 'node:crypto';
import { readFile, lstat } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const root = path.resolve(fileURLToPath(new URL('../../', import.meta.url)));
export async function verifyReference() {
  const manifest = JSON.parse(
    await readFile(path.join(root, 'reference/client-manifest.json'), 'utf8'),
  );
  for (const file of manifest.files) {
    const target = path.resolve(root, file.path);
    if (!target.startsWith(root + path.sep)) throw new Error(`Invalid manifest path: ${file.path}`);
    const stat = await lstat(target);
    if (!stat.isFile() || stat.isSymbolicLink())
      throw new Error(`Expected a regular file: ${file.path}`);
    const bytes = await readFile(target);
    const hash = createHash('sha256').update(bytes).digest('hex');
    if (bytes.length !== file.bytes || hash !== file.sha256)
      throw new Error(`Snapshot mismatch: ${file.path}`);
  }
  console.log(`Verified ${manifest.files.length} files; build ${manifest.buildHash}`);
  return manifest;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  await verifyReference();
}
