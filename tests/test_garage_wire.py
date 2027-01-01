"""Independent Python inventory encoder against the actual C staging cache."""
import ctypes as C
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from server.protocol import garage_protocol as wire

ROOT=Path(__file__).resolve().parents[1]


class Entry(C.Structure):
    _fields_=[('id',C.c_ubyte*16),('model',C.c_uint32)]


class View(C.Structure):
    _fields_=[(n,C.c_uint) for n in ('active','pending','valid','working','status')]+[
        (n,C.c_uint32) for n in ('count','building_count','building_total','pending_cursor')]+[
        (n,C.c_uint64) for n in ('revision','building_revision','floor','pending_revision','deadline')]+[
        ('session',C.c_ubyte*16),('nonce',C.c_ubyte*16),('cars',Entry*4096),('building',Entry*4096)]


class GarageWireTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory();target=Path(cls.temp.name)/'garage.so'
        subprocess.run(['clang','-std=c11','-shared','-fPIC','-O2','-Wall','-Wextra','-Werror',
            '-Wno-unused-function','-Isrc','tests/test_garage_wire.c','-o',str(target)],cwd=ROOT,check=True)
        cls.lib=C.CDLL(str(target))
        cls.lib.fixture_begin.argtypes=[C.POINTER(View),C.c_void_p]
        cls.lib.fixture_leave.argtypes=[C.POINTER(View)]
        cls.lib.fixture_request.argtypes=[C.POINTER(View),C.c_void_p,C.c_void_p]
        cls.lib.fixture_receive.argtypes=[C.POINTER(View),C.c_void_p,C.c_uint,C.c_uint64]
        cls.lib.fixture_current.argtypes=[C.POINTER(View),C.c_void_p,C.c_uint64]
        cls.lib.fixture_owns.argtypes=[C.POINTER(View),C.c_void_p,C.c_uint64,C.c_uint32]
        assert cls.lib.fixture_size()==C.sizeof(View)

    @classmethod
    def tearDownClass(cls):cls.temp.cleanup()

    def setUp(self):
        self.view=View();self.session=b's'*16;self.nonce=b'n'*16
        self.lib.fixture_begin(C.byref(self.view),self.session)

    def request(self,nonce=None):
        nonce=nonce or self.nonce;out=(C.c_ubyte*36)()
        self.assertTrue(self.lib.fixture_request(C.byref(self.view),nonce,out))
        return wire.decode(bytes(out))

    def reply(self,cursor=0,total=1,revision=7,status=0,rows=None,session=None,nonce=None):
        if rows is None:
            rows=[] if status else [{'id':'%032x'%(i+1),'model':3176+i} for i in range(cursor,min(cursor+50,total))]
        return wire.encode(session or self.session,nonce or self.nonce,
            {'cursor':cursor,'total':total,'revision':revision,'status':status,'cars':rows})

    def receive(self,raw,now=100):
        return self.lib.fixture_receive(C.byref(self.view),raw,len(raw),now)

    def current(self,now=100):return self.lib.fixture_current(C.byref(self.view),self.session,now)
    def owns(self,model=3176,now=100):return self.lib.fixture_owns(C.byref(self.view),self.session,now,model)

    def test_publish_only_after_all_pages_complete_at_one_revision(self):
        self.assertEqual(self.request(),(self.nonce,None,0))
        self.assertTrue(self.receive(self.reply(total=55)))
        self.assertFalse(self.current());self.assertFalse(self.owns())
        self.assertEqual(self.request(b'm'*16),(b'm'*16,7,50))
        self.assertFalse(self.receive(self.reply(cursor=50,total=55,revision=8,nonce=b'm'*16)))
        self.assertTrue(self.receive(self.reply(cursor=50,total=55,nonce=b'm'*16),200))
        self.assertEqual(self.view.count,55);self.assertEqual(self.view.revision,7)
        self.assertTrue(self.owns());self.assertTrue(self.owns(3230,200));self.assertFalse(self.owns(999,200))
        self.assertTrue(self.current(2199));self.assertFalse(self.current(2200))

    def test_not_modified_refreshes_complete_snapshot_and_expired_cache_can_revalidate(self):
        self.request();self.receive(self.reply())
        self.assertEqual(self.request(b'm'*16),(b'm'*16,7,0))
        self.assertTrue(self.receive(self.reply(status=304,nonce=b'm'*16),1000))
        self.assertTrue(self.current(2999));self.assertFalse(self.current(3000))
        self.request(b'z'*16)
        self.assertTrue(self.receive(self.reply(status=304,nonce=b'z'*16),4000));self.assertTrue(self.current(4000))

    def test_wrong_identity_nonce_cursor_size_order_or_record_rejected_without_mutation(self):
        self.request();good=self.reply()
        bad=[good[:-1],good+b'!',self.reply(session=b'x'*16),self.reply(nonce=b'x'*16),
             good[:48]+struct.pack('<I',50)+good[52:],good[:56]+struct.pack('<I',51)+good[60:],
             good[:64]+bytes(16)+good[80:],good[:80]+bytes(4)]
        before=bytes(self.view)
        for raw in bad:
            self.assertFalse(self.receive(raw));self.assertEqual(bytes(self.view),before)
        self.assertFalse(self.receive(good,2**64-100));self.assertEqual(bytes(self.view),before)
        self.assertTrue(self.receive(good));self.assertFalse(self.receive(good))

    def test_sorted_across_page_boundary_and_conflict_restarts_without_partial_publish(self):
        self.request();self.receive(self.reply(total=51));self.request(b'm'*16)
        duplicate=self.reply(cursor=50,total=51,nonce=b'm'*16,rows=[{'id':'%032x'%50,'model':3176}])
        self.assertFalse(self.receive(duplicate));self.assertFalse(self.current())
        conflict=self.reply(cursor=50,total=51,revision=8,status=409,nonce=b'm'*16)
        self.assertTrue(self.receive(conflict));self.assertFalse(self.view.working)
        self.assertEqual(self.request(b'z'*16),(b'z'*16,None,0))
        self.assertFalse(self.receive(self.reply(revision=7,nonce=b'z'*16)))
        self.assertTrue(self.receive(self.reply(revision=8,total=0,nonce=b'z'*16)))
        self.assertTrue(self.current());self.assertEqual(self.view.count,0)

    def test_session_leave_discards_cached_rows_and_storage_failure_withholds_garage(self):
        self.request();self.receive(self.reply());self.assertTrue(self.owns())
        self.request(b'm'*16);self.assertTrue(self.receive(self.reply(status=503,total=0,revision=0,nonce=b'm'*16)))
        self.assertFalse(self.owns());self.assertFalse(self.current())
        self.lib.fixture_leave(C.byref(self.view));self.assertEqual(bytes(self.view),bytes(C.sizeof(View)))
        self.lib.fixture_begin(C.byref(self.view),b'x'*16);self.request()
        self.assertFalse(self.receive(self.reply()));self.assertFalse(self.current())

    def test_full_bounded_inventory_and_explicit_too_large_refusal(self):
        for cursor in range(0,4096,50):
            self.request()
            self.assertTrue(self.receive(self.reply(cursor=cursor,total=4096),cursor+100))
        self.assertEqual(self.view.count,4096);self.assertTrue(self.current(4200))
        self.request();self.assertTrue(self.receive(self.reply(status=413,total=4096),4300))
        self.assertFalse(self.current(4300))


if __name__=='__main__':unittest.main()
