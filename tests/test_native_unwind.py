"""Static unwind grouping keeps chained cold fragments and rejects guessed bounds."""
import struct
import unittest

from tools.native_unwind import RuntimeFunction, UnwindError, UnwindTable


def table(functions, headers, *, max_chain=64, max_functions=1000):
    data = bytearray(0x400)
    for rva, header in headers.items():
        data[rva-0x800:rva-0x800+len(header)] = header
    return UnwindTable(b''.join(struct.pack('<III', *entry) for entry in functions),
                       bytes(data), 0x800, 0x1000,
                       max_chain=max_chain, max_functions=max_functions)


def chained(parent, *, count=0, frame=0):
    return bytes((1 | (4 << 3), 0, count, frame))+b'\0'*(((count+1)&~1)*2)+struct.pack('<III', *parent)


class NativeUnwindTests(unittest.TestCase):
    def test_primary_and_multilevel_adjacent_and_cold_fragments(self):
        primary, second, cold = (0x100, 0x110, 0x800), (0x110, 0x130, 0x820), (0x200, 0x240, 0x840)
        other = (0x300, 0x320, 0x860)
        parsed = table([primary, second, cold, other], {
            0x800: b'\1\0\0\0', 0x820: chained(primary, count=1),
            0x840: chained(second, count=3), 0x860: b'\1\0\0\0'})
        group = parsed.group(0x220)
        self.assertEqual(group.primary, RuntimeFunction(*primary))
        self.assertEqual(group.fragments, tuple(RuntimeFunction(*v) for v in (primary, second, cold)))
        self.assertEqual(group.intervals, ((0x100, 0x130), (0x200, 0x240)))
        self.assertEqual(parsed.group(0x108), group)
        self.assertNotEqual(parsed.group(0x308), group)

    def test_missing_leaf_or_gap_never_invents_extent(self):
        parsed = table([(0x100, 0x110, 0x800)], {0x800: b'\1\0\0\0'})
        for rva in (0x99, 0x110, 0x111, True):
            with self.subTest(rva=rva), self.assertRaises(UnwindError): parsed.group(rva)

    def test_cycle_and_bounded_chain_refused(self):
        first, second, third = (0x100, 0x110, 0x800), (0x120, 0x130, 0x820), (0x140, 0x150, 0x840)
        parsed = table([first, second], {0x800: chained(second), 0x820: chained(first)})
        with self.assertRaisesRegex(UnwindError, 'Cyclic'): parsed.group(0x100)
        parsed = table([first, second, third], {0x800: chained(second), 0x820: chained(third),
                                               0x840: b'\1\0\0\0'}, max_chain=2)
        with self.assertRaisesRegex(UnwindError, 'excessive'): parsed.group(0x100)
        # Cached parents must not make an overlong logical chain appear short.
        parsed.primary(RuntimeFunction(*third))
        parsed.primary(RuntimeFunction(*second))
        with self.assertRaisesRegex(UnwindError, 'excessive'): parsed.primary(RuntimeFunction(*first))

    def test_chain_parent_must_match_registered_entry_and_frame(self):
        first, second = (0x100, 0x110, 0x800), (0x120, 0x130, 0x820)
        parsed = table([first, second], {0x800: b'\1\0\0\0', 0x820: chained((0x100, 0x111, 0x800))})
        with self.assertRaisesRegex(UnwindError, 'exact registered'): parsed.group(0x120)
        parsed = table([first, second], {0x800: b'\1\0\0\0', 0x820: chained(first, frame=5)})
        with self.assertRaisesRegex(UnwindError, 'frame'): parsed.group(0x120)

    def test_version_flags_truncation_handler_and_array_bounds(self):
        for header in (b'\2\0\0\0', bytes((1 | (5 << 3), 0, 0, 0)), b'\1\0\xff\0',
                       bytes((1 | (1 << 3), 0, 0, 0))+b'\0'*4):
            with self.subTest(header=header):
                parsed = UnwindTable(struct.pack('<III', 0x100, 0x110, 0x800), header, 0x800, 0x1000)
                with self.assertRaises(UnwindError): parsed.group(0x100)
        parsed = UnwindTable(struct.pack('<III', 0x100, 0x110, 0x800),
                             bytes((1 | (1 << 3), 0, 0, 0))+struct.pack('<I', 0x600), 0x800, 0x1000)
        self.assertEqual(parsed.group(0x100).intervals, ((0x100, 0x110),))

    def test_unsorted_overlapping_misaligned_or_oversized_table_refused(self):
        cases = [[(0x120, 0x130, 0x800), (0x100, 0x110, 0x820)],
                 [(0x100, 0x130, 0x800), (0x120, 0x140, 0x820)],
                 [(0x100, 0x110, 0x801)], [(0x100, 0x100, 0x800)]]
        for entries in cases:
            with self.subTest(entries=entries), self.assertRaises(UnwindError): table(entries, {})
        with self.assertRaises(UnwindError): table([(0x100, 0x110, 0x800), (0x120, 0x130, 0x820)], {}, max_functions=1)
        with self.assertRaises(UnwindError): UnwindTable(b'\0', b'\1\0\0\0', 0x800, 0x1000)


if __name__ == '__main__':
    unittest.main()
