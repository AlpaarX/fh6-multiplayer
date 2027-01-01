import struct
import unittest
from tools import observe_pause_properties as ui


class PausePropertiesTests(unittest.TestCase):
    def fixture(self):
        fields = {}
        for rva, getter, setter, label, owner in ui.DESCRIPTORS.values():
            for off, value in zip(ui.FIELDS, (0x63F8CF8, getter, setter, label, owner)):
                fields[ui.code.BASE+rva+off] = ui.code.BASE+value
        for at,value in ui.CONVERTERS.items():fields[ui.code.BASE+at]=ui.code.BASE+value
        return fields

    def test_only_fixed_descriptor_fields_are_read_no_values_or_heap(self):
        fields = self.fixture();reads = []
        def read(a, n):
            self.assertEqual(n, 8);self.assertIn(a, ui.ALLOWED);reads.append(a)
            return struct.pack('<Q', fields[a])
        value = ui.sample(read)
        self.assertEqual(value['state'], 'ready')
        self.assertFalse(value['ui_values_read'])
        self.assertEqual(len(reads),2*len(ui.ALLOWED))

    def test_uninitialized_or_foreign_callback_cannot_be_ready(self):
        fields = self.fixture()
        fields[ui.code.BASE+0xA9B8580] = 0
        self.assertEqual(ui.sample(lambda a,n: struct.pack('<Q', fields[a]))['state'], 'unavailable')
        fields[ui.code.BASE+0xA9B8580] = ui.code.BASE+0x39A3EB1
        self.assertEqual(ui.sample(lambda a,n: struct.pack('<Q', fields[a]))['state'], 'unavailable')

    def test_descriptor_change_during_sample_is_unstable(self):
        fields = self.fixture();calls = {}
        def read(a, n):
            calls[a] = calls.get(a, 0)+1
            return struct.pack('<Q', fields[a]+(calls[a] > 1))
        self.assertEqual(ui.sample(read)['state'], 'unstable')

    def test_garage_plan_reads_only_fixed_metadata_and_preserves_null_setters(self):
        fields={}
        for rva,getter,setter,label,owner in ui.GARAGE_DESCRIPTORS.values():
            for off,value in zip(ui.FIELDS,(0x63F8CF8,getter,setter,label,owner)):
                fields[ui.code.BASE+rva+off]=ui.code.BASE+value if value else 0
        def read(a,n):
            self.assertEqual(n,8);self.assertIn(a,fields)
            return struct.pack('<Q',fields[a])
        value=ui.sample(read,descriptors=ui.GARAGE_DESCRIPTORS,converters={})
        self.assertEqual(value['state'],'ready');self.assertEqual(value['bytes'],160)
        self.assertFalse(value['ui_values_read']);self.assertIsNone(value['level_converter_matching'])


if __name__ == '__main__':unittest.main()
