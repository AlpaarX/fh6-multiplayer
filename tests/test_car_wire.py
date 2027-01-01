"""Independent Python encoder -> actual portable C selection/expiry decoder."""
import ctypes as C
from pathlib import Path
import subprocess
import tempfile
import unittest
from server.protocol import car_protocol as car

ROOT=Path(__file__).resolve().parents[1]


class CarUse(C.Structure):
    _fields_=[('supported',C.c_uint),('pending',C.c_uint),('allowed',C.c_uint),
              ('enforced',C.c_uint),('status',C.c_uint),('model',C.c_uint32),
              ('stream',C.c_uint64),('deadline',C.c_uint64),
              ('nonce',C.c_ubyte*16),('instance',C.c_ubyte*16),
              ('chosen',C.c_ubyte*16),('requested',C.c_ubyte*16)]


class CarWireTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory()
        target=Path(cls.temp.name)/'car.so'
        subprocess.run(['clang','-std=c11','-shared','-fPIC','-O2','-Wall','-Wextra',
            '-Werror','-Wno-unused-function','-Isrc','tests/test_car_wire.c','-o',str(target)],cwd=ROOT,check=True)
        cls.lib=C.CDLL(str(target))
        cls.lib.fixture_request.argtypes=[C.POINTER(CarUse),C.c_uint64,C.c_uint32,C.c_void_p,C.c_void_p]
        cls.lib.fixture_request_instance.argtypes=[C.POINTER(CarUse),C.c_uint64,C.c_uint32,C.c_void_p,C.c_void_p,C.c_void_p]
        cls.lib.fixture_car_use_size.restype=C.c_size_t
        cls.lib.fixture_receive.argtypes=[C.POINTER(CarUse),C.c_void_p,C.c_void_p,C.c_uint,C.c_uint64]
        cls.lib.fixture_allowed.argtypes=[C.POINTER(CarUse),C.c_uint64,C.c_uint32,C.c_uint64]

    @classmethod
    def tearDownClass(cls):cls.temp.cleanup()

    def setUp(self):
        self.state=CarUse(supported=1)
        self.session=b's'*16;self.nonce=b'n'*16
        self.owned={'id':'11'*16,'model':4222,'revision':9}
        self.request()

    def request(self,model=4222,nonce=None,instance=None,stream=901):
        out=(C.c_ubyte*car.REQUEST.size)()
        self.assertTrue(self.lib.fixture_request_instance(C.byref(self.state),stream,model,
                       nonce or self.nonce,instance,out))
        return bytes(out)

    def receive(self,raw,now=100):
        return self.lib.fixture_receive(C.byref(self.state),self.session,raw,len(raw),now)

    def allowed(self,model=4222,now=100):
        return self.lib.fixture_allowed(C.byref(self.state),901,model,now)

    def test_request_and_python_reply_authorize_exact_instance_until_expiry(self):
        self.assertEqual(car.decode(self.request()),(self.nonce,901,4222,None))
        self.assertFalse(self.allowed())
        self.assertTrue(self.receive(car.encode(self.session,self.nonce,901,True,self.owned)))
        self.assertTrue(self.allowed(now=2099));self.assertFalse(self.allowed(now=2100))
        self.assertFalse(self.allowed(model=99))
        self.assertEqual(car.decode(self.request())[3],self.owned['id'])

    def test_wrong_session_nonce_stream_model_truncation_or_extension_never_authorizes(self):
        valid=car.encode(self.session,self.nonce,901,True,self.owned)
        bad=[valid[:-1],valid+b'!',car.encode(b'x'*16,self.nonce,901,True,self.owned),
             car.encode(self.session,b'x'*16,901,True,self.owned),
             car.encode(self.session,self.nonce,999,True,self.owned),
             car.encode(self.session,self.nonce,901,True,{**self.owned,'model':99})]
        for raw in bad:
            self.assertFalse(self.receive(raw));self.assertFalse(self.allowed())
        self.assertFalse(self.receive(valid,2**64-100))
        self.assertTrue(self.receive(valid));self.assertFalse(self.receive(valid))

    def test_denial_model_change_and_dropped_reply_fail_closed(self):
        self.assertTrue(self.receive(car.encode(self.session,self.nonce,901,True,self.owned)))
        self.request(model=99,nonce=b'z'*16)
        self.assertFalse(self.allowed());self.assertFalse(self.allowed(model=99))
        self.assertTrue(self.receive(car.encode(self.session,b'z'*16,901,True,status=403)))
        self.assertEqual(self.state.status,403);self.assertFalse(self.allowed(model=99))
        self.request(model=99)
        self.assertFalse(self.allowed(model=99,now=3000))

    def test_disabled_policy_and_older_server_are_explicitly_separate(self):
        self.assertTrue(self.receive(car.encode(self.session,self.nonce,901,False)))
        self.assertTrue(self.allowed());self.assertFalse(self.state.enforced)
        self.state=CarUse(supported=0)
        self.assertTrue(self.allowed())

    def test_ctypes_layout_matches_actual_c_state(self):
        self.assertEqual(C.sizeof(CarUse),self.lib.fixture_car_use_size())

    def test_same_model_copy_change_withholds_old_grant_until_exact_new_ack(self):
        first=bytes.fromhex(self.owned['id']);second=b'\x22'*16
        self.request(instance=first)
        self.assertTrue(self.receive(car.encode(self.session,self.nonce,901,True,self.owned)))
        self.assertTrue(self.allowed())
        nonce=b'b'*16
        self.assertEqual(car.decode(self.request(nonce=nonce,instance=second))[3],second.hex())
        self.assertFalse(self.allowed())
        self.assertEqual(bytes(self.state.instance),bytes(16))
        # An ACK for A can neither satisfy B's nonce nor substitute A under B's nonce.
        self.assertFalse(self.receive(car.encode(self.session,self.nonce,901,True,self.owned)))
        self.assertFalse(self.receive(car.encode(self.session,nonce,901,True,self.owned)))
        self.assertTrue(self.state.pending);self.assertFalse(self.allowed())
        second_owned={**self.owned,'id':second.hex()}
        self.assertTrue(self.receive(car.encode(self.session,nonce,901,True,second_owned)))
        self.assertTrue(self.allowed());self.assertEqual(bytes(self.state.instance),second)

    def test_exact_copy_denied_or_unavailable_never_falls_back_to_another_copy(self):
        chosen=b'\x33'*16
        for i,status in enumerate((403,503)):
            nonce=bytes([ord('x')+i])*16
            self.assertEqual(car.decode(self.request(nonce=nonce,instance=chosen))[3],chosen.hex())
            self.assertTrue(self.receive(car.encode(self.session,nonce,901,True,status=status)))
            self.assertFalse(self.allowed());self.assertEqual(bytes(self.state.instance),bytes(16))
            self.assertEqual(car.decode(self.request(nonce=b'r'*16,instance=chosen))[3],chosen.hex())
            self.assertEqual(bytes(self.state.chosen),chosen)

    def test_auto_choice_pins_granted_copy_but_new_stream_clears_prior_copy(self):
        self.assertTrue(self.receive(car.encode(self.session,self.nonce,901,True,self.owned)))
        self.assertEqual(car.decode(self.request())[3],self.owned['id'])
        # A new stream without a committed choice must not reuse the prior copy or grant.
        self.assertIsNone(car.decode(self.request(stream=902,nonce=b'z'*16))[3])
        self.assertFalse(self.lib.fixture_allowed(C.byref(self.state),902,4222,100))
        self.assertEqual(bytes(self.state.chosen),bytes(16))
        self.assertEqual(bytes(self.state.instance),bytes(16))
        self.assertFalse(self.receive(car.encode(self.session,self.nonce,901,True,self.owned)))

    def test_clear_explicit_choice_drops_prior_grant_even_when_model_is_unchanged(self):
        chosen=bytes.fromhex(self.owned['id'])
        self.request(instance=chosen)
        self.assertTrue(self.receive(car.encode(self.session,self.nonce,901,True,self.owned)))
        self.assertIsNone(car.decode(self.request(nonce=b'c'*16))[3])
        self.assertFalse(self.allowed());self.assertEqual(bytes(self.state.chosen),bytes(16))


if __name__=='__main__':unittest.main()
