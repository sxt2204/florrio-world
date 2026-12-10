import fs from 'node:fs';

const args = process.argv.slice(2);
const file = args.shift();
let rootName = '';
let json = false;
while (args.length) {
  const option = args.shift();
  if (option === '--root') rootName = args.shift() ?? '';
  else if (option === '--json') json = true;
  else throw new Error(`Unknown option: ${option}`);
}
if (!file) {
  throw new Error('Usage: node sample-summary.mjs FILE [--root SYMBOL] [--json]');
}

const roots = [];
const stack = [];
let inGraph = false;
for (const line of fs.readFileSync(file, 'utf8').split('\n')) {
  if (line === 'Call graph:') {
    inGraph = true;
    continue;
  }
  if (!inGraph) continue;
  if (line.startsWith('Total number in stack') || line.startsWith('Sort by top of stack')) break;
  const match = line.match(/^([ +!:|.]*)(\d+) (.+)$/);
  if (!match) continue;
  const node = {
    depth: match[1].length,
    count: Number(match[2]),
    name: match[3].split('  (in ')[0],
    children: [],
  };
  while (stack.length && stack.at(-1).depth >= node.depth) stack.pop();
  if (stack.length) stack.at(-1).children.push(node);
  else roots.push(node);
  stack.push(node);
}
if (!roots.length) throw new Error('No sample call graph found');

const selected = [];
function select(node) {
  if (node.name.includes(rootName)) selected.push(node);
  else node.children.forEach(select);
}
if (rootName) roots.forEach(select);
else selected.push(roots[0]);
if (!selected.length) throw new Error(`No stack frame matched ${rootName}`);

const symbols = new Map();
function visit(node, ancestors) {
  const row = symbols.get(node.name) ?? { symbol: node.name, inclusive: 0, self: 0 };
  if (!ancestors.has(node.name)) row.inclusive += node.count;
  const childCount = node.children.reduce((sum, child) => sum + child.count, 0);
  if (childCount > node.count) throw new Error(`Invalid sample tree at ${node.name}`);
  row.self += node.count - childCount;
  symbols.set(node.name, row);
  const next = new Set(ancestors);
  next.add(node.name);
  node.children.forEach((child) => visit(child, next));
}
selected.forEach((node) => visit(node, new Set()));
const samples = selected.reduce((sum, node) => sum + node.count, 0);
const rows = [...symbols.values()]
  .map((row) => ({ ...row, percent: (100 * row.inclusive) / samples }))
  .sort((a, b) => b.inclusive - a.inclusive);
if (rows.reduce((sum, row) => sum + row.self, 0) !== samples) {
  throw new Error('Exclusive sample counts do not sum to the selected roots');
}
if (json) {
  console.log(JSON.stringify({ file, root: rootName || roots[0].name, samples, symbols: rows }, null, 2));
} else {
  console.log(`Samples: ${samples}; root: ${rootName || roots[0].name}`);
  console.log('  inclusive     self       %  symbol');
  for (const row of rows.slice(0, 35)) {
    console.log(
      `${String(row.inclusive).padStart(11)} ${String(row.self).padStart(8)} ` +
        `${row.percent.toFixed(2).padStart(7)}  ${row.symbol.slice(0, 160)}`,
    );
  }
}
