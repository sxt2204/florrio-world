import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import test from 'node:test';

test('generated base stats and all XP boundaries agree with original client WASM', () => {
  const output = execFileSync(process.execPath,
    [fileURLToPath(new URL('../tools/client/extract-level-stats.mjs', import.meta.url)), '--check'],
    { encoding: 'utf8' });
  assert.match(output, /all 398 XP boundaries passed/);
});
