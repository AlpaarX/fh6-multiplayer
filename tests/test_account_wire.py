import subprocess
import tempfile
from pathlib import Path
import unittest
from server.protocol import account_protocol as wire

ROOT=Path(__file__).resolve().parents[1]


class AccountWireTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory()
        cls.binary=Path(cls.temp.name)/'account-wire'
        subprocess.run(['clang','-I'+str(ROOT/'src'),'-std=c11','-O1','-Wall','-Wextra',
                        '-Werror','-Wno-unused-function','-fsanitize=address,undefined',
                        str(ROOT/'tests/account_wire_fixture.c'),'-o',str(cls.binary)],check=True)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def packet(self):
        return wire.encode(bytes([1])+bytes(15),bytes([2])+bytes(15),
            {'revision':2**40,'credits':999999999,'xp':2147483647,'level':2147484,
             'xp_per_level':1000,'account':'ab'*32,'display_name':'レーサー 7'})

    def run_packet(self,p):
        return subprocess.run([str(self.binary)],input=p,capture_output=True)

    def test_python_encode_native_decode_unicode_and_integer_boundaries(self):
        result=self.run_packet(self.packet())
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertEqual(result.stdout.decode(),
            f'{2**40} 999999999 2147483647 2147484 1000 '+ 'ab'*32+'\nレーサー 7\n')

    def test_native_rejects_malformed_and_other_session_nonce(self):
        p=self.packet()
        bad=[p[:n] for n in (0,8,40,97,len(p)-1)]+[p+b'!']
        for offset,value in ((0,0),(8,3),(24,3),(56,0),(60,0),(96,192),(98,0)):
            edited=bytearray(p);edited[offset]=value;bad.append(bytes(edited))
        for packet in bad:
            with self.subTest(packet=packet.hex()[:40]):
                result=self.run_packet(packet)
                self.assertEqual(result.returncode,2,result.stderr)

    def test_request_requires_exact_size_and_nonzero_nonce(self):
        p=wire.REQUEST.pack(b'FH6ACQ01',b'n'*16)
        self.assertEqual(wire.request_nonce(p),b'n'*16)
        for invalid in (p[:-1],p+b'!',wire.REQUEST.pack(b'FH6ACQ01',bytes(16))):
            with self.assertRaises(ValueError):wire.request_nonce(invalid)
