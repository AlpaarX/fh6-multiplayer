import struct
import unittest
from tools import observe_level_policy as policy


class LevelPolicyTests(unittest.TestCase):
    def fixture(self):
        self.memory={}
        self.memory[policy.code.BASE+0xA810C20,16]=struct.pack('<QQ',0x10000,0x100A0)
        self.memory[0x10004,8]=struct.pack('<II',0,0)
        self.memory[0x10010,16]=struct.pack('<QQ',0x20000,0x2003C)
        for i,(level,xp) in enumerate(((1,0),(2,2800),(3,6100))):
            self.memory[0x20004+i*20,8]=struct.pack('<II',level,xp)
        self.memory[0x10054,8]=struct.pack('<II',1,10000)
        self.memory[0x10060,16]=struct.pack('<QQ',0x30000,0x30014)
        self.memory[0x30004,8]=struct.pack('<II',1,10000)
        return lambda at,size:self.memory[at,size]

    def test_only_public_threshold_fields_and_exact_strides(self):
        result=policy.sample(self.fixture())
        self.assertEqual(result['state'],'ready');self.assertFalse(result['player_data_read'])
        self.assertEqual(result['levels'][2],{'level':3,'minimum_xp':6100})

    def test_bad_stride_refused(self):
        read=self.fixture();self.memory[0x10010,16]=struct.pack('<QQ',0x20000,0x2003D)
        with self.assertRaisesRegex(ValueError,'table'):policy.sample(read)

    def test_unordered_thresholds_refused(self):
        read=self.fixture();self.memory[0x20018,8]=struct.pack('<II',2,0)
        with self.assertRaisesRegex(ValueError,'ordered'):policy.sample(read)

    def test_changed_table_refused(self):
        read=self.fixture();calls={}
        def changing(at,size):
            calls[at,size]=calls.get((at,size),0)+1
            if (at,size)==(0x10004,8) and calls[at,size]>1:return bytes(8)
            if (at,size)==(0x10054,8) and calls[at,size]>1:return bytes(8)
            return read(at,size)
        self.assertEqual(policy.sample(changing)['state'],'unstable')
