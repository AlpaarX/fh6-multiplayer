"""Captured wheel geometry, native/Python parity, and relay stream admission."""
import ctypes
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

import session_protocol as aux
from pose_protocol import Pose, IDENTITY, encode
from pose_relay import Relay


class SkidProtocolTests(unittest.TestCase):
    room=b'0123456789abcdef'

    @classmethod
    def setUpClass(cls):
        cls.tmp=tempfile.TemporaryDirectory()
        source=Path(cls.tmp.name)/'skid.c';library=source.with_suffix('.so')
        source.write_text('#include "session/session_wire.h"\nint valid(const void *p,unsigned n,const unsigned char *room){return aux_valid(p,n,room);}\n')
        subprocess.run(['cc','-shared','-fPIC','-O2','-I',str(Path(__file__).resolve().parents[1]/'src'),str(source),'-o',str(library)],check=True,capture_output=True)
        cls.native=ctypes.CDLL(str(library));cls.native.valid.argtypes=[ctypes.c_void_p,ctypes.c_uint,ctypes.c_char_p]

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def frame(self):
        raw=(Path(__file__).parent/'fixtures/world-skids-20261104.bin').read_bytes()
        frame=bytearray(aux.SKID_HEADER.pack(200,123456)+bytes(4*aux.SKID_WHEEL_BYTES))
        for wheel in range(4):
            offset=32+wheel*192;record=raw[offset:offset+80];vertices=raw[offset+80:offset+192]
            values=(*struct.unpack_from('<3f',vertices),*struct.unpack_from('<3f',vertices,56),
                    *struct.unpack_from('<3f',vertices,12),*struct.unpack_from('<3f',record,32),
                    *struct.unpack_from('<3f',record,48),struct.unpack_from('<I',vertices,52)[0],
                    0,int(struct.unpack_from('<f',vertices,36)[0]),struct.unpack_from('<f',vertices,48)[0])
            at=aux.SKID_HEADER.size+wheel*aux.SKID_WHEEL_BYTES
            struct.pack_into('<I',frame,at,1|2)
            frame[at+4:at+4+76]=aux.SKID_GEOMETRY.pack(*values)
        return bytes(frame)

    def admitted(self,data):
        packet=aux.Auxiliary(aux.SKID,1,100,5,data)
        raw=aux.HEADER.pack(aux.MAGIC,self.room,aux.SKID,1,100,5,len(data))+data
        try:aux.validate(packet);python=True
        except ValueError:python=False
        native=bool(self.native.valid(raw,len(raw),self.room))
        self.assertEqual(native,python)
        return python

    def test_captured_geometry_round_trip_and_native_parity(self):
        frame=self.frame();self.assertEqual(len(frame),640);self.assertTrue(self.admitted(frame))
        packet=aux.Auxiliary(aux.SKID,1,100,5,frame)
        self.assertEqual(aux.decode(aux.encode(packet,self.room),self.room),packet)
        seeded=bytearray(frame);at=aux.SKID_HEADER.size
        struct.pack_into('<I',seeded,at,1|2|8);seeded[at+80:at+156]=seeded[at+4:at+80]
        self.assertTrue(self.admitted(bytes(seeded)))

    def test_invalid_geometry_flags_seed_and_recipient(self):
        cases=[]
        for offset,fmt,value in [(0,'Q',0),(8,'Q',0),(16,'I',16),(16,'I',8),
                                 (20,'f',float('nan')),(20+64,'I',4),(20+68,'I',256),
                                 (20+36,'f',1000001)]:
            data=bytearray(self.frame());struct.pack_into('<'+fmt,data,offset,value);cases.append(bytes(data))
        data=bytearray(self.frame());data[96]=1;cases.append(bytes(data))  # hidden seed bytes
        cases.extend([self.frame()[:-1],self.frame()+b'\0',aux.SKID_HEADER.pack(200,1)+bytes(624)])
        for data in cases:
            with self.subTest(data=data[:24]):self.assertFalse(self.admitted(data))

    def test_stop_without_geometry_and_registered_relay_only(self):
        stop=bytearray(aux.SKID_HEADER.pack(200,1)+bytes(624));struct.pack_into('<I',stop,16,4)
        self.assertTrue(self.admitted(bytes(stop)))
        relay=Relay(self.room);host=('127.0.0.1',100);guest=('127.0.0.1',200)
        relay.receive(encode(Pose(peer=1,stream=100,sequence=1,car_id=1215,position=(0,0,0),basis=IDENTITY),self.room),host,0)
        relay.receive(encode(Pose(peer=2,stream=200,sequence=1,car_id=1215,position=(0,0,0),basis=IDENTITY),self.room),guest,.1)
        packet=aux.Auxiliary(aux.SKID,1,100,5,self.frame());raw=aux.encode(packet,self.room)
        self.assertEqual(relay.receive(raw,host,.2),[(guest,raw)])
        self.assertEqual(relay.peers[1].seen,0)
        self.assertEqual(relay.receive(raw,('127.0.0.1',999),.3),[])
        wrong=aux.Auxiliary(aux.SKID,1,101,6,self.frame())
        self.assertEqual(relay.receive(aux.encode(wrong,self.room),host,.4),[])
