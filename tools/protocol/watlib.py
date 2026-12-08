"""Locate the same routine across two original-Wasm snapshots.

Matches are navigation only. They say where to look in a new snapshot; the
caller must re-read the constants, table slots and branch shapes it needs from
the located body before recording any protocol fact.

Usage (from the repository root):

    python3 tools/protocol/watlib.py locate reference/OLD/evidence/protocol/new.wat.gz \\
        reference/NEW/evidence/protocol/new.wat.gz 2459 3887
"""
from collections import Counter
from difflib import SequenceMatcher
from pathlib import Path
import gzip
import re
import sys

HEAD = re.compile(r'^  \((func|table|memory|global|export|elem|data|type|import|start)\b', re.M)
FUNC_ID = re.compile(r'^  \(func \(;(\d+);\)')


class Wat:
    def __init__(self, text):
        self.text = text
        self.funcs = {}
        self.exports = {}
        heads = list(HEAD.finditer(text))
        for position, head in enumerate(heads):
            if head[1] != 'func':
                continue
            end = heads[position + 1].start() if position + 1 < len(heads) else len(text)
            body = text[head.start():end].rstrip()
            found = FUNC_ID.match(body)
            if found:
                self.funcs[int(found[1])] = body
        self.properties = {i: _properties(body) for i, body in self.funcs.items()}

    def find_name(self, needle):
        """Every function whose body mentions a literal token, e.g. a data address."""
        return sorted(i for i, body in self.funcs.items() if needle in body)


def load(path):
    path = Path(path)
    data = gzip.decompress(path.read_bytes()) if path.suffix == '.gz' else path.read_bytes()
    return Wat(data.decode('utf-8'))


def _drop(body):
    body = re.sub(r'\(;[^;]*;\)|;;[^\n]*', '', body)
    body = re.sub(r'\(type \d+\)', '(type T)', body)
    body = re.sub(r'\bcall \d+', 'call C', body)
    body = re.sub(r'(local\.(?:get|set|tee)|global\.(?:get|set)) \d+', r'\1 V', body)
    body = re.sub(r'\bbr(?:_if|_table)? [\d\s]+', 'br L', body)
    body = re.sub(r'offset=\d+', 'offset=O', body)
    return body


def _properties(body):
    """Fingerprints used to pre-filter and rank candidate pairs."""
    lines = [line.strip() for line in _drop(body).splitlines() if line.strip()]
    words = Counter(re.match(r'^\(?(\S+)', line).group(1) for line in lines if line)
    shape = '\n'.join(re.sub(r'\bi(?:32|64)\.const -?\d+', 'const N', line) for line in lines)
    exact = '\n'.join(re.sub(r'\bf(?:32|64)\.const [^)\s]+', 'fconst F', line) for line in lines)
    return dict(lines=len(lines), bag=words, text=shape, exact=exact,
                bagLines=Counter(lines), exactLines=Counter(exact.splitlines()))


def normalize(body):
    return _properties(body)['text']


def overlap(a, b):
    """Multiset overlap in [0, 1]; robust for functions with thousands of repeated lines."""
    total = max(sum(a.values()), sum(b.values()), 1)
    return sum((a & b).values()) / total


def similarity(source, props):
    return overlap(source['bagLines'], props['bagLines'])


def exact_similarity(source, props):
    return overlap(source['exactLines'], props['exactLines'])


def locate(old, new, old_index, top=5, min_ratio=0.25):
    """Rank new-build functions by instruction-shape overlap with one old body."""
    source = old.properties[old_index]
    rows = []
    for index, props in new.properties.items():
        if props['lines'] == 0:
            continue
        if not 0.4 <= props['lines'] / source['lines'] <= 2.5:
            continue
        ratio = similarity(source, props)
        if ratio < min_ratio:
            continue
        rows.append((ratio, index))
    rows.sort(reverse=True)
    common = [row for row in rows[:max(top, 40)]]
    common.sort(key=lambda row: (exact_similarity(source, new.properties[row[1]]), row[0]), reverse=True)
    return [(exact_similarity(source, new.properties[index]), index) for _, index in common][:top]


def function_at_line(wat, line):
    """Return the function index that owns a 1-based WAT line number."""
    found = None
    position = 1
    for match in re.finditer(r'^  \(func \(;(\d+);\)', wat.text, re.M):
        position += wat.text.count('\n', position, match.start())
        if position > line:
            break
        found = int(match[1])
    return found


def main(argv):
    if len(argv) < 4:
        print(__doc__)
        return 2
    action = argv[0]
    old = load(argv[1])
    new = load(argv[2])
    for argument in argv[3:]:
        if action == 'locate':
            target = int(argument)
            print(f'--- old {target} ({len(old.funcs[target].splitlines())} lines) ---')
            for ratio, index in locate(old, new, target):
                print(f'  {ratio:.3f}  new {index} ({len(new.funcs[index].splitlines())} lines)')
        elif action == 'dump':
            print(new.funcs[int(argument)])
        elif action == 'dump-old':
            print(old.funcs[int(argument)])
        elif action == 'at-line':
            print(function_at_line(new, int(argument)))
        elif action == 'grep':
            for index in new.find_name(argument):
                print(index)
        else:
            print(__doc__)
            return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
