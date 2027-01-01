"""Group static AMD64 v1 unwind fragments; no process access or code execution.

This is a bounds-research helper, not a stack unwinder or proof of callable ABI.
Inputs are immutable bytes from an independently identified executable/snapshot.
It returns only registered intervals, never a guessed span across missing code.
"""
from bisect import bisect_right
from dataclasses import dataclass
import struct

MAX_FUNCTIONS = 1_000_000
MAX_CHAIN = 64


class UnwindError(ValueError):
    pass


@dataclass(frozen=True, order=True)
class RuntimeFunction:
    begin: int
    end: int
    unwind: int


@dataclass(frozen=True)
class FunctionGroup:
    primary: RuntimeFunction
    fragments: tuple

    @property
    def intervals(self):
        """Merge adjacent registered fragments, retaining every unscanned gap."""
        merged = []
        for fragment in self.fragments:
            if merged and merged[-1][1] == fragment.begin:
                merged[-1] = (merged[-1][0], fragment.end)
            else:
                merged.append((fragment.begin, fragment.end))
        return tuple(merged)


class UnwindTable:
    def __init__(self, pdata, unwind_data, unwind_rva, image_size, *,
                 max_functions=MAX_FUNCTIONS, max_chain=MAX_CHAIN):
        if (type(pdata) is not bytes or type(unwind_data) is not bytes or
                type(image_size) is not int or not 0 < image_size <= 0xffffffff or
                type(unwind_rva) is not int or not 0 <= unwind_rva < image_size or
                len(unwind_data) > image_size-unwind_rva or
                type(max_functions) is not int or not 1 <= max_functions <= MAX_FUNCTIONS or
                type(max_chain) is not int or not 1 <= max_chain <= MAX_CHAIN or
                not pdata or len(pdata) % 12 or len(pdata)//12 > max_functions):
            raise UnwindError('Invalid bounded static unwind inputs')
        functions = tuple(RuntimeFunction(*values) for values in struct.iter_unpack('<III', pdata))
        previous = None
        for function in functions:
            if (not 0 <= function.begin < function.end <= image_size or
                    not 0 < function.unwind < image_size or function.unwind % 4 or
                    previous is not None and function.begin < previous.end):
                raise UnwindError('Invalid, overlapping or unsorted runtime functions')
            previous = function
        self.functions = functions
        self._starts = tuple(function.begin for function in functions)
        self._registered = frozenset(functions)
        self._data = unwind_data
        self._data_rva = unwind_rva
        self._image_size = image_size
        self._max_chain = max_chain
        self._roots = {}
        self._headers = {}

    def _read(self, rva, size):
        offset = rva-self._data_rva
        if offset < 0 or size < 0 or offset > len(self._data)-size:
            raise UnwindError('Unwind metadata outside supplied static bytes')
        return self._data[offset:offset+size]

    def _header(self, function):
        if function in self._headers:
            return self._headers[function]
        first, _, count, frame = self._read(function.unwind, 4)
        flags = first >> 3
        if first & 7 != 1 or flags & ~7 or flags & 4 and flags & 3:
            raise UnwindError('Unsupported unwind version or incompatible flags')
        # CountOfCodes includes continuation slots; the physical array is padded
        # to an even number of 2-byte slots before any chained RUNTIME_FUNCTION.
        slots = (count+1) & ~1
        self._read(function.unwind+4, slots*2)
        parent = None
        if flags & 4:
            parent = RuntimeFunction(*struct.unpack('<III', self._read(function.unwind+4+slots*2, 12)))
            if parent not in self._registered:
                raise UnwindError('Chained parent is not an exact registered runtime function')
        elif flags & 3:
            handler, = struct.unpack('<I', self._read(function.unwind+4+slots*2, 4))
            if not 0 < handler < self._image_size:
                raise UnwindError('Invalid handler RVA')
        result = (frame, parent)
        self._headers[function] = result
        return result

    def primary(self, function):
        if function not in self._registered:
            raise UnwindError('Runtime function is not registered')
        path, visited, depth = [], set(), 0
        current = function
        while current not in self._roots:
            if current in visited or len(path) >= self._max_chain:
                raise UnwindError('Cyclic or excessive unwind chain')
            visited.add(current)
            path.append(current)
            frame, parent = self._header(current)
            if parent is None:
                primary = current
                break
            if self._header(parent)[0] != frame:
                raise UnwindError('Chained frame register/offset differs')
            current = parent
        else:
            primary, depth = self._roots[current]
            if len(path)+depth > self._max_chain:
                raise UnwindError('Cyclic or excessive unwind chain')
        for fragment in reversed(path):
            depth += 1
            self._roots[fragment] = (primary, depth)
        return primary

    def group(self, rva):
        if type(rva) is not int or not 0 <= rva < self._image_size:
            raise UnwindError('Select an image-relative code address')
        index = bisect_right(self._starts, rva)-1
        if index < 0 or rva >= self.functions[index].end:
            # A leaf function may have no .pdata entry. Do not invent its bounds.
            raise UnwindError('No registered runtime function covers this RVA')
        primary = self.primary(self.functions[index])
        fragments = tuple(function for function in self.functions if self.primary(function) == primary)
        return FunctionGroup(primary, fragments)
