import struct
import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from probe_population import BASE, Caps, FINGERPRINTS, resolve


class Memory:
    def __init__(self):
        self.data = {}
        self.writes = []
        self.fail_at = None
        self.owner, self.festival, self.traffic = 0x30000, 0x40000, 0x50000
        for rva, data in FINGERPRINTS.items():
            self.put(BASE + rva, data)
        for at, value in ((BASE + 0xA882A18, 0x10000), (0x10008, 0x20000),
                          (0x200E8, 0x21000), (0x21000 + 203 * 16, self.owner),
                          (self.owner, BASE + 0x6A5CD58),
                          (self.owner + 0x120, self.festival), (self.owner + 0x128, self.traffic),
                          (self.festival, BASE + 0x6501C68), (self.traffic, BASE + 0x6DDF780),
                          (self.owner + 0x138, 0x60000), (self.owner + 0x140, 0x70000),
                          (0x60000, BASE + 0x6501B58), (0x70000, BASE + 0x6501D60),
                          (0x60040, self.festival), (0x70040, self.traffic)):
            self.put(at, struct.pack('<Q', value))
        self.put(BASE + 0xA819FD4, struct.pack('<I', 203))
        for at, value in ((self.festival + 0x14, 11), (self.festival + 0x18, -1), (self.traffic + 0x14, 18)):
            self.put(at, struct.pack('<i', value))

    def put(self, at, data):
        self.data.update({at + i: v for i, v in enumerate(data)})

    def read(self, at, size):
        return bytes(self.data[at + i] for i in range(size))

    def q(self, at):
        return struct.unpack('<Q', self.read(at, 8))[0]

    def validate(self):
        return None

    def write(self, at, data):
        self.writes.append(at)
        if at == self.fail_at:
            self.fail_at = None
            self.put(at, data[:1])
            return 1
        self.put(at, data)
        return len(data)


class PopulationProbeTest(unittest.TestCase):
    def test_exact_fields_and_restoration(self):
        memory = Memory()
        caps = Caps(memory, memory.write)
        caps.disable()
        self.assertEqual(resolve(memory)[4], (0, 0, 0))
        caps.restore()
        self.assertEqual(resolve(memory)[4], (11, -1, 18))
        self.assertEqual(set(memory.writes), set(caps.identity[3]))

    def test_partial_apply_restores_attempted_field(self):
        memory = Memory()
        caps = Caps(memory, memory.write)
        memory.fail_at = memory.festival + 0x18
        with self.assertRaises(RuntimeError):
            caps.disable()
        caps.restore()
        self.assertEqual(resolve(memory)[4], (11, -1, 18))

    def test_wrong_service_or_loader_refused_before_writes(self):
        for address in (0x30000, 0x60040, BASE + 0xBB42F0):
            memory = Memory()
            memory.put(address, bytes(8))
            with self.assertRaises(ValueError):
                Caps(memory, memory.write)
            self.assertEqual(memory.writes, [])

    def test_restore_failure_retains_attempts_for_retry(self):
        memory = Memory()
        caps = Caps(memory, memory.write)
        caps.disable()
        memory.fail_at = memory.traffic + 0x14
        with self.assertRaises(RuntimeError):
            caps.restore()
        self.assertTrue(caps.attempted)
        caps.restore()
        self.assertEqual(resolve(memory)[4], (11, -1, 18))

    def test_owner_change_refuses_stale_write(self):
        memory = Memory()
        caps = Caps(memory, memory.write)
        memory.put(0x21000 + 203 * 16, struct.pack('<Q', 0x80000))
        memory.put(0x80000, bytes(8))
        with self.assertRaises(ValueError):
            caps.disable()
        self.assertEqual(memory.writes, [])


if __name__ == '__main__':
    unittest.main()
