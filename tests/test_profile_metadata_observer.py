"""Fixed typed metadata only; synthetic read seams never access a game."""
import json
import struct
import unittest

from tools import observe_profile_lifecycle as observer


class ProfileMetadataTests(unittest.TestCase):
    def setUp(self):
        self.manager, self.profile, self.task = 0x100000, 0x200000, 0x300000
        self.fields = {
            (observer.GLOBAL, 8): self.manager,
            (self.manager, 8): observer.MANAGER_VTABLE,
            (self.manager+0x178, 8): self.profile,
            (self.profile, 8): observer.PROFILE_VTABLE,
            (self.profile+0x88, 1): 1,
            (self.profile+0x58, 8): 0x400000,
            (self.profile+0x450, 8): self.task,
            (self.task+0x10, 1): 1,
        }
        self.reads = []

    def read(self, address, size):
        self.reads.append((address, size))
        self.assertIn((address, size), self.fields, 'unexpected field or profile-value read')
        value = self.fields[address, size]
        return bytes([value]) if size == 1 else struct.pack('<Q', value)

    def test_exact_typed_chain_outputs_only_redacted_metadata(self):
        result = observer.sample(self.read, {})
        self.assertEqual(result['state'], 'observed')
        self.assertTrue(result['ready'])
        self.assertTrue(result['map_present'])
        self.assertTrue(result['pending_work_present'])
        self.assertTrue(result['completion_flag'])
        self.assertEqual(result['observed_owner_label'], 1)
        self.assertEqual(result['observed_pending_label'], 2)
        self.assertEqual(self.reads.count((self.task+0x10, 1)), 1)
        self.assertNotIn(str(self.manager), json.dumps(result))
        self.assertNotIn(str(self.profile), json.dumps(result))
        self.assertNotIn(str(self.task), json.dumps(result))

    def test_missing_manager_or_profile_does_not_follow_other_pointers(self):
        self.fields[observer.GLOBAL, 8] = 0
        self.assertEqual(observer.sample(self.read, {})['state'], 'manager-unavailable')
        self.assertEqual(self.reads, [(observer.GLOBAL, 8)])
        self.fields[observer.GLOBAL, 8] = self.manager
        self.fields[self.manager+0x178, 8] = 0
        self.reads.clear()
        self.assertEqual(observer.sample(self.read, {})['state'], 'profile-unavailable')
        self.assertFalse(any(self.profile <= at < self.profile+0x4E0 for at, _ in self.reads))

    def test_wrong_type_or_unproven_readiness_refuses(self):
        self.fields[self.manager, 8] = 0
        with self.assertRaises(observer.MetadataError):
            observer.sample(self.read, {})
        self.assertNotIn((self.manager+0x178, 8), self.reads)
        self.fields[self.manager, 8] = observer.MANAGER_VTABLE
        self.fields[self.profile, 8] = 0
        with self.assertRaises(observer.MetadataError):
            observer.sample(self.read, {})
        self.assertNotIn((self.profile+0x58, 8), self.reads)
        self.fields[self.profile, 8] = observer.PROFILE_VTABLE
        self.fields[self.profile+0x88, 1] = 2
        with self.assertRaises(observer.MetadataError):
            observer.sample(self.read, {})

    def test_changing_task_relationship_never_reads_stale_completion(self):
        calls = 0
        def changing(address, size):
            nonlocal calls
            if address == self.profile+0x450:
                calls += 1
                if calls == 2:
                    return struct.pack('<Q', 0x500000)
            return self.read(address, size)
        self.assertEqual(observer.sample(changing, {})['state'], 'unstable')
        self.assertNotIn((self.task+0x10, 1), self.reads)

    def test_owner_or_readiness_change_cannot_publish_stable_sample(self):
        calls = 0
        def changing(address, size):
            nonlocal calls
            if address == observer.GLOBAL:
                calls += 1
                if calls == 2:
                    return struct.pack('<Q', 0x600000)
            return self.read(address, size)
        self.assertEqual(observer.sample(changing, {})['state'], 'unstable')
        calls = 0
        def loading(address, size):
            nonlocal calls
            if address == self.profile+0x88:
                calls += 1
                if calls == 2:
                    return b'\0'
            return self.read(address, size)
        self.assertEqual(observer.sample(loading, {})['state'], 'unstable')

    def test_no_pending_work_and_stable_opaque_identity_label(self):
        self.fields[self.profile+0x450, 8] = 0
        aliases = {}
        first = observer.sample(self.read, aliases)
        second = observer.sample(self.read, aliases)
        self.assertEqual(first['observed_owner_label'], second['observed_owner_label'])
        self.assertFalse(first['pending_work_present'])
        self.assertIsNone(first['completion_flag'])
        self.assertNotIn((self.task+0x10, 1), self.reads)

    def test_invalid_duration_refused_before_process_access(self):
        for value in (0, 61, True, 1.5):
            with self.assertRaises(observer.MetadataError):
                observer.observe(1, 'not-accessed.exe', value)

    def facade(self, mode):
        root, sentinel, first, second = 0x500000, 0x600000, 0x700000, 0x800000
        self.fields.update({(observer.GLOBAL, 8): root, (root, 8): observer.FACADE_VTABLE,
                            (root+0x70, 1): mode, (root+0x80, 8): 2,
                            (root+0x78, 8): sentinel, (sentinel, 8): first,
                            (first, 8): second, (first+0x10, 8): self.manager,
                            (second+0x10, 8): self.manager})
        return root, sentinel, first, second

    def test_proven_facade_first_and_second_selectors(self):
        for mode in (0, 1):
            with self.subTest(mode=mode):
                root, sentinel, first, second = self.facade(mode)
                self.reads.clear()
                result = observer.sample(self.read, {})
                self.assertTrue(result['ready'])
                self.assertEqual(result['facade_selector_mode'], mode)
                self.assertEqual(result['facade_manager_count'], 2)
                self.assertIn(((second if mode == 0 else first)+0x10, 8), self.reads)
                self.assertNotIn(((first if mode == 0 else second)+0x10, 8), self.reads)

    def test_facade_bounds_cycles_and_changed_links_refuse(self):
        root, sentinel, first, second = self.facade(0)
        self.fields[root+0x80, 8] = 17
        with self.assertRaises(observer.MetadataError):
            observer.sample(self.read, {})
        self.fields[root+0x80, 8] = 2
        self.fields[first, 8] = first
        with self.assertRaises(observer.MetadataError):
            observer.sample(self.read, {})
        self.fields[first, 8] = second
        calls = 0
        def changing(address, size):
            nonlocal calls
            if address == root+0x70:
                calls += 1
                if calls == 2:
                    return b'\x01'
            return self.read(address, size)
        self.assertEqual(observer.sample(changing, {})['state'], 'unstable')


if __name__ == '__main__':
    unittest.main()
