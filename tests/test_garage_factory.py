import struct
import unittest
from tools import observe_garage_factory as factory


class GarageFactoryTests(unittest.TestCase):
    def fixture(self):
        base=factory.code.BASE
        return {base+0xA99F828:0x10000,0x10000:base+0x6400000,
                base+0x6400000:base+0x1000,base+0x6400008:base+0x2000,base+0x6400010:base+0x3000}

    def test_only_fixed_factory_type_and_three_static_methods_are_read(self):
        words=self.fixture();reads=[]
        def read(at,size):
            self.assertEqual(size,8);self.assertIn(at,words);reads.append(at)
            return struct.pack('<Q',words[at])
        result=factory.sample(read)
        self.assertEqual(result['method_rvas'],[0x1000,0x2000,0x3000]);self.assertEqual(result['bytes'],80)
        self.assertEqual(len(reads),10);self.assertFalse(result['native_values_read'])

    def test_foreign_vtable_or_instability_refuses(self):
        words=self.fixture();words[0x10000]=0x20000
        with self.assertRaises(ValueError):factory.sample(lambda at,size:struct.pack('<Q',words[at]))
        words=self.fixture();calls={}
        def read(at,size):
            calls[at]=calls.get(at,0)+1
            return struct.pack('<Q',words[at]+(calls[at]>1))
        with self.assertRaises(ValueError):factory.sample(read)

    def test_collection_types_read_only_fixed_static_method_prefixes(self):
        base=factory.code.BASE;reads=[]
        allowed={base+rva+offset for rva in (0x7031DB0,0x6C2CE28,0x7023FA0,0x6E25248)
                 for offset in range(0,0x40,8)}
        def read(at,size):
            self.assertIn(at,allowed);self.assertEqual(size,8);reads.append(at)
            return struct.pack('<Q',base+0x1000)
        result=factory.sample_collection_types(read)
        self.assertEqual(len(reads),64);self.assertEqual(result['bytes'],512)
        self.assertEqual(result['method_rvas']['item'],[0x1000]*8)
        self.assertFalse(result['native_values_read']);self.assertFalse(result['native_calls'])
        with self.assertRaises(ValueError):factory.sample_collection_types(lambda at,size:bytes(8))
