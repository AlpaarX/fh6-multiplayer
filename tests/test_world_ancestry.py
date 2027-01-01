"""Local forensic ancestry must not survive native pool reuse or ambiguity."""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

from tools.decode_world_effects import fractures

ROOT = Path(__file__).resolve().parents[1]
PLACEMENT = bytes.fromhex('ffffffffffffffff2824010013001800')


def body(slot, *, address=None, state=0, key=PLACEMENT, position=(1., 2., 3.), resource=17):
    raw = bytearray(0x1d0)
    raw[0x30:0x40] = key
    raw[0xa8:0xb8] = key
    struct.pack_into('<12f', raw, 0x60, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)
    struct.pack_into('<3f', raw, 0x90, *position)
    struct.pack_into('<I', raw, 0x110, resource)
    struct.pack_into('<I', raw, 0x140, state)
    return dict(slot=slot, address=hex(address or 0x10000+slot*0x1000),
                native_bytes=raw.hex(), position=list(position), type110=resource)


def baseline(*objects, stamp=1):
    return dict(event='baseline', time=stamp, objects=list(objects))


def added(obj, stamp=2):
    return dict(event='object_added', time=stamp, object=obj)


class WorldAncestryTests(unittest.TestCase):
    def test_observed_generation_deduplicates_children_and_keeps_original_pose(self):
        original = body(1)
        moved = body(1, state=4, position=(20., 20., 20.))
        rows = [baseline(original), dict(event='object_state', time=2, before=original, after=moved),
                added(body(2, state=5), 3), added(body(3, state=5), 4)]
        result = fractures(rows)
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['position'], (1., 2., 3.))
        self.assertEqual(result[0]['identity_scope'], 'local_capture')
        self.assertEqual(result[0]['source_slot'], 1)

    def test_removal_never_refreshes_stale_parent_and_slot_reuse_gets_new_generation(self):
        parent = body(1)
        stats = {}
        rows = [baseline(parent), added(body(2, state=5)),
                dict(event='object_removed', time=3, object=parent),
                added(body(3, state=5), 4), added(body(1, position=(4., 5., 6.)), 5),
                added(body(4, state=5), 6)]
        result = fractures(rows, statistics=stats)
        self.assertEqual([r['position'] for r in result], [(1., 2., 3.), (4., 5., 6.)])
        self.assertNotEqual(result[0]['source_generation'], result[1]['source_generation'])
        self.assertEqual(stats['unmatched_children'], 1)

    def test_ambiguous_live_placement_is_not_attributed(self):
        first, second = body(1), body(2)
        stats = {}
        rows = [baseline(first, second), added(body(3, state=5)),
                dict(event='object_removed', time=3, object=second), added(body(4, state=5), 4)]
        result = fractures(rows, statistics=stats)
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['first_debris_slot'], 4)
        self.assertEqual(stats['ambiguous_children'], 1)

    def test_baseline_debris_and_removed_debris_are_not_new_fractures(self):
        parent, child = body(1), body(2, state=5)
        self.assertEqual(fractures([baseline(parent, child),
                                   dict(event='object_removed', time=2, object=child)]), [])

    def test_same_row_replacement_can_observe_source_then_retires_it(self):
        parent, child = body(1), body(1, state=5, resource=99)
        stats = {}
        rows = [baseline(parent), dict(event='object_replaced', time=2, before=parent, after=child),
                added(body(3, state=5), 3)]
        result = fractures(rows, statistics=stats)
        self.assertEqual(len(result), 1)
        self.assertEqual(stats['unmatched_children'], 1)

    def test_nonparent_state_and_replacement_retire_prior_generation(self):
        parent = body(1)
        for state in (1, 2, 3, 6):
            with self.subTest(state=state):
                changed = body(1, state=state)
                rows = [baseline(parent), dict(event='object_state', time=2, before=parent, after=changed),
                        added(body(2, state=5), 3)]
                self.assertEqual(fractures(rows), [])
                self.assertEqual(fractures([baseline(parent), added(changed), added(body(2, state=5), 3)]), [])
        replacement_key = bytes.fromhex('ffffffffffffffff2824010015001a00')
        replacement = body(1, key=replacement_key, position=(9., 8., 7.), resource=99)
        rows = [baseline(parent), dict(event='object_replaced', time=2, before=parent, after=replacement),
                added(body(2, state=5), 3), added(body(3, state=5, key=replacement_key), 4)]
        result = fractures(rows)
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]['position'], (9., 8., 7.))

    def test_capture_gaps_and_new_baselines_cannot_borrow_old_parents(self):
        rows = [baseline(body(1)), dict(event='sample_unavailable', time=2),
                added(body(2, state=5), 3), baseline(body(3, state=5), stamp=4)]
        self.assertEqual(fractures(rows), [])
        rows = [baseline(body(1)), dict(event='object_removed', time=2, object=body(1)),
                dict(event='object_state', time=3, before=body(1), after=body(1, state=5))]
        self.assertEqual(fractures(rows), [])
        malformed = body(1)
        malformed['native_bytes'] = '00'
        with self.assertRaises(ValueError): fractures([baseline(malformed)])

    def test_cli_new_output_private_permissions_and_input_preservation(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source, output = root/'capture.jsonl', root/'events.jsonl'
            source.write_text('\n'.join(json.dumps(r) for r in [baseline(body(1)), added(body(2, state=5))])+'\n')
            before = source.read_bytes()
            command = [sys.executable, str(ROOT/'tools/decode_world_effects.py'), str(source), '--output', str(output)]
            result = subprocess.run(command, capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('unique=1 identity_scope=local_capture unmatched=0 ambiguous=0', result.stdout)
            evidence = output.read_bytes()
            repeated = subprocess.run(command, capture_output=True, text=True, timeout=5)
            self.assertNotEqual(repeated.returncode, 0)
            self.assertEqual(output.read_bytes(), evidence)
            self.assertEqual(source.read_bytes(), before)
            if os.name == 'posix': self.assertEqual(output.stat().st_mode & 0o777, 0o600)


if __name__ == '__main__':
    unittest.main()
