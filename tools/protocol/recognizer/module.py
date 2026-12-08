"""Read one original Wasm module for offline protocol analysis."""

from bisect import bisect_right
from hashlib import sha256
import io
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def _leb(source, signed=False):
    value = 0
    for shift in range(0, 35, 7):
        data = source.read(1)
        if not data:
            break
        byte = data[0]
        value |= (byte & 127) << shift
        if byte < 128:
            if signed and byte & 64:
                value -= 1 << (shift + 7)
            return value
    raise ValueError("invalid Wasm 32-bit LEB128")


def _segments(wasm):
    source = io.BytesIO(wasm)
    if source.read(8) != b'\x00asm\x01\x00\x00\x00':
        raise ValueError("expected a WebAssembly core module")
    while section := source.read(1):
        size = _leb(source)
        end = source.tell() + size
        if end > len(wasm):
            raise ValueError("truncated Wasm section")
        if section == b'\x0b':
            result = []
            for _ in range(_leb(source)):
                flags = _leb(source)
                if flags not in (0, 1, 2):
                    raise ValueError("unsupported Wasm data segment")
                if flags == 2 and _leb(source) != 0:
                    raise ValueError("multiple Wasm memories are unsupported")
                address = None
                if flags != 1:
                    if source.read(1) != b'\x41':
                        raise ValueError("expected constant data segment address")
                    address = _leb(source, signed=True) & 0xffffffff
                    if source.read(1) != b'\x0b':
                        raise ValueError("unsupported data segment initializer")
                length = _leb(source)
                if length > end - source.tell():
                    raise ValueError("truncated Wasm data segment")
                data = source.read(length)
                if address is not None and data:
                    result.append((address, data))
            if source.tell() != end:
                raise ValueError("unexpected bytes after Wasm data segments")
            return result
        source.seek(end)
    return []


class Module:
    def __init__(self, path):
        self.path = Path(path)
        self.wasm = self.path.read_bytes()
        self.sha256 = sha256(self.wasm).hexdigest()
        self.segments = _segments(self.wasm)
        self.functions = {}
        self.decls = {}
        self.table = {}
        self.exports = {}
        self._addresses = sorted(base for base, _ in self.segments)
        self._data = dict(self.segments)
        if (len(self._addresses) != len(self._data) or
                any(b + len(self._data[b]) > following
                    for b, following in zip(self._addresses, self._addresses[1:]))):
            raise ValueError("overlapping Wasm data segments are unsupported")
        # wasm2wat validates the module; both representations come from the same bytes.
        try:
            with tempfile.TemporaryFile() as output:
                process = subprocess.run(["wasm2wat", "--no-debug-names", "-"], input=self.wasm,
                                         stdout=output, stderr=subprocess.PIPE)
                if process.returncode:
                    raise ValueError(process.stderr.decode(errors="replace").strip())
                output.seek(0)
                self._parse(output)
        except FileNotFoundError as error:
            raise ValueError("wasm2wat is required (install WABT)") from error

    def _parse(self, source):
        comments = re.compile(rb'\s*\(;.*?;\)|\s*;;.*$')
        func = re.compile(rb'  \(func \(;(\d+);\)')
        export = re.compile(rb'  \(export "([^"]+)" \((\w+) (\d+)\)\)')
        elem = re.compile(rb'  \(elem \(;\d+;\) \(i32\.const (\d+)\) func ([\d ]+)\)')
        current, body = None, []
        for raw in source:
            if raw.startswith(b'  (') or raw.startswith(b')'):
                if current is not None:
                    self.functions[current] = tuple(body)
                current, body = None, []
                if match := func.match(raw):
                    current = int(match[1])
                    self.decls[current] = raw.strip().decode()
                elif match := export.match(raw):
                    self.exports[match[1].decode()] = (match[2].decode(), int(match[3]))
                elif match := elem.match(raw):
                    self.table.update(enumerate(map(int, match[2].split()), start=int(match[1])))
                continue
            if current is not None:
                ins = comments.sub(b'', raw.strip())
                if ins.endswith(b')') and raw.rstrip().endswith(b')'):
                    # WABT writes the function's closing ')' after its last instruction.
                    # '(result ...)' and '(type ...)' belong to individual instructions.
                    if ins.count(b')') > ins.count(b'('):
                        ins = ins[:-1].rstrip()
                if ins and not ins.startswith(b'(local '):
                    body.append(sys.intern(ins.decode()))
        if current is not None:
            self.functions[current] = tuple(body)

    def data_at(self, address, size):
        """Read initialized data. Gaps in Wasm linear memory are zero-filled."""
        if not 0 <= address <= 0xffffffff or not 0 <= size <= 0x1000000:
            raise ValueError("invalid Wasm memory range")
        end = address + size
        result = bytearray(size)
        idx = max(0, bisect_right(self._addresses, address) - 1)
        for index in range(idx, len(self._addresses)):
            base = self._addresses[index]
            if base >= end:
                break
            data = self._data[base]
            left, right = max(base, address), min(base + len(data), end)
            if left < right:
                result[left-address:right-address] = data[left-base:right-base]
        return bytes(result)
