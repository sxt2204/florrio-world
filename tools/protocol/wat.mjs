// Index original client WAT text and locate the same function across builds.
//
// A match is navigation only: it says where to look in the new snapshot, never
// that the located function keeps its old semantics. The caller must re-read
// the constants and branch shapes it actually needs from the new body.
import { createReadStream } from 'node:fs';
import { createHash } from 'node:crypto';
import { createGunzip } from 'node:zlib';

const sha = (text) => createHash('sha256').update(text).digest('hex');

async function readText(path) {
  const stream = path.endsWith('.gz')
    ? createReadStream(path).pipe(createGunzip())
    : createReadStream(path);
  const chunks = [];
  for await (const chunk of stream) chunks.push(chunk);
  return Buffer.concat(chunks).toString('utf8');
}

// Split the module text into per-function bodies plus the module-level tables.
export function parseWat(text) {
  const heads = [...text.matchAll(/^  \((func|table|memory|global|export|elem|data|type|import|start)\b/gm)];
  const funcs = new Map();
  const types = [];
  const elemSegments = [];
  const dataSegments = [];
  const globals = new Map();
  const exports = new Map();
  const imports = [];
  for (let i = 0; i < heads.length; i += 1) {
    const head = heads[i];
    const end = i + 1 < heads.length ? heads[i + 1].index : text.length;
    const body = text.slice(head.index, end).trimEnd();
    const kind = head[1];
    if (kind === 'func') {
      const match = /^  \(func \(;(\d+);\)/.exec(body.slice(0, 80));
      if (match) funcs.set(Number(match[1]), body);
    } else if (kind === 'type') {
      types.push(body);
    } else if (kind === 'elem') {
      const at = /^  \(elem \(;(\d+);\) \(i32\.const (\d+)\) func([^)]*)/.exec(body);
      if (at) {
        const indices = at[3].trim() ? at[3].trim().split(/\s+/).map(Number) : [];
        elemSegments.push({ segment: Number(at[1]), offset: Number(at[2]), functions: indices });
      }
    } else if (kind === 'data') {
      const at = /^  \(data \(;(\d+);\) \(i32\.const (\d+)\)/.exec(body);
      if (at) dataSegments.push({ segment: Number(at[1]), offset: Number(at[2]) });
    } else if (kind === 'global') {
      const at = /^  \(global \(;(\d+);\) \(mut ([^)]+)\)/.exec(body);
      const init = /\(i32\.const (-?\d+)\)/.exec(body);
      if (at) globals.set(Number(at[1]), { type: at[2], init: init ? Number(init[1]) : null });
    } else if (kind === 'export') {
      const at = /^  \(export "([^"]+)" \(func \(;(\d+);\)\)\)/.exec(body);
      if (at) exports.set(at[1], Number(at[2]));
    } else if (kind === 'import') {
      imports.push(body);
    }
  }
  return { funcs, types, elemSegments, dataSegments, globals, exports, imports };
}

const stripComments = (text) => text.replace(/\(;[^;]*;\)/g, '');

// Mnemonic-only signature: catches "same code, different constant".
export function shape(body) {
  const lines = stripComments(body.replace(/^[^\n]*\n/, '')).split('\n');
  const parts = [];
  for (const raw of lines) {
    const line = raw.trim();
    if (!line || line.startsWith('(param') || line.startsWith('(result') || line.startsWith('(local')) continue;
    const word = line.replace(/^\(/, '').split(/[\s(]/)[0];
    if (!word) continue;
    parts.push(word);
  }
  return parts.join(' ');
}

// Same as shape, but keeps the operands that version updates usually keep.
export function shapeWithSmallConstants(body) {
  const lines = stripComments(body.replace(/^[^\n]*\n/, '')).split('\n');
  const parts = [];
  for (const raw of lines) {
    let line = raw.trim().replace(/\(;@\d+;\)/g, '');
    if (!line || line.startsWith('(param') || line.startsWith('(result') || line.startsWith('(local')) continue;
    line = line
      .replace(/\b(local\.(?:get|set|tee)|global\.(?:get|set)) \d+/g, '$1 V')
      .replace(/\bbr(?:_if|_table)? [\d\s]+/g, 'br L')
      .replace(/\bcall \d+/g, 'call C')
      .replace(/\b(i32|i64|f32|f64)\.const (-?[\d.]+)/g, (_, k, v) => `${k}.const ${Math.abs(Number(v)) > 4096 ? 'BIG' : v}`)
      .replace(/offset=\d+/g, 'offset=O')
      .replace(/\(type \d+\)/g, '(type T)');
    parts.push(line);
  }
  return parts.join('\n');
}

export async function loadBuild(watPath) {
  const text = await readText(watPath);
  const parsed = parseWat(text);
  const byShape = new Map();
  const byShapeConstants = new Map();
  for (const [index, body] of parsed.funcs) {
    const key = shape(body);
    if (!byShape.has(key)) byShape.set(key, []);
    byShape.get(key).push(index);
    const key2 = shapeWithSmallConstants(body);
    if (!byShapeConstants.has(key2)) byShapeConstants.set(key2, []);
    byShapeConstants.get(key2).push(index);
  }
  return { ...parsed, text, byShape, byShapeConstants, sha256: sha(text) };
}

// Resolve which new-build function corresponds to each old-build function.
// Returns { matches: Map<old, {new, tier}>, ambiguities: [...] }.
export function matchFunctions(oldBuild, newBuild) {
  const matches = new Map();
  const ambiguous = [];
  for (const index of oldBuild.funcs.keys()) {
    const body = oldBuild.funcs.get(index);
    const tier1 = newBuild.byShapeConstants.get(shapeWithSmallConstants(body));
    if (tier1 && tier1.length === 1) {
      matches.set(index, { index: tier1[0], tier: 'shape+constants' });
      continue;
    }
    const tier2 = newBuild.byShape.get(shape(body));
    if (tier2 && tier2.length === 1) {
      matches.set(index, { index: tier2[0], tier: 'shape' });
      continue;
    }
    ambiguous.push({ index, candidates: (tier1 ?? tier2 ?? []).slice(0, 8), reason: tier1 || tier2 ? 'multiple' : 'absent' });
  }
  return { matches, ambiguous };
}

export function functionSlice(build, index) {
  return build.funcs.get(index);
}

// Every `i32.const N` immediately followed by `i32.store8`, i.e. a written opcode byte.
export function store8Constants(body) {
  const lines = body.split('\n');
  const rows = [];
  for (let i = 0; i < lines.length - 1; i += 1) {
    const at = /^i32\.const (-?\d+)$/.exec(lines[i].trim());
    if (at && /i32\.store8\b/.test(lines[i + 1])) rows.push({ line: i + 1, value: Number(at[1]) });
  }
  return rows;
}

export function init() {
  return 0;
}
