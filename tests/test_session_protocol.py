import ctypes
from dataclasses import replace
from pathlib import Path
import subprocess
import tempfile
import unittest
import session_protocol as aux
from pose_protocol import Pose,IDENTITY,encode
from pose_relay import Relay

class SessionProtocolTests(unittest.TestCase):
    room=b'0123456789abcdef'
    def test_utf8_chat_and_ack_roundtrip(self):
        p=aux.Auxiliary(aux.CHAT,2,200,1,'Hello, привет 👋'.encode())
        self.assertEqual(aux.decode(aux.encode(p,self.room),self.room),p)
        ack=replace(p,kind=aux.CHAT_ACK,data=aux.ACK.pack(1,100,5))
        self.assertEqual(aux.decode(aux.encode(ack,self.room),self.room),ack)
    def test_identity_stats_and_server_ping_roundtrip(self):
        import struct
        for kind,data in ((aux.IDENTITY,'Linux Driver'.encode()),(aux.PING,struct.pack('<Q',12345)),(aux.PONG,struct.pack('<Q',12345)),(aux.STATS,struct.pack('<I',34))):
            packet=aux.Auxiliary(kind,1,100,20,data)
            self.assertEqual(aux.decode(aux.encode(packet,self.room),self.room),packet)
        for kind,data in ((aux.IDENTITY,b'x'*97),(aux.IDENTITY,b'bad\nname'),(aux.PING,b'123'),(aux.PONG,b'123456789'),(aux.STATS,b'')):
            with self.assertRaises(ValueError):aux.encode(aux.Auxiliary(kind,1,100,20,data),self.room)
        relay=Relay(self.room);address=('127.0.0.1',100)
        relay.receive(encode(Pose(1,100,1,4222,(10,20,30),IDENTITY),self.room),address,0)
        ping=aux.Auxiliary(aux.PING,1,100,2,struct.pack('<Q',42))
        result=relay.receive(aux.encode(ping,self.room),address,.1)
        self.assertEqual(len(result),1);self.assertEqual(result[0][0],address)
        self.assertEqual(aux.decode(result[0][1],self.room),replace(ping,kind=aux.PONG))
        self.assertEqual(relay.peers[1].seen,0)
        self.assertEqual(relay.receive(aux.encode(ping,self.room),('127.0.0.1',101),.2),[])
    def test_spawn_host_only_recipient_pose_and_ack(self):
        import struct
        spawn=aux.Auxiliary(aux.SPAWN,1,100,7,aux.SPAWN_DATA.pack(200,10,20,30,*IDENTITY))
        self.assertEqual(aux.decode(aux.encode(spawn,self.room),self.room),spawn)
        for invalid in (replace(spawn,peer=2),replace(spawn,data=spawn.data[:-1]),replace(spawn,data=aux.SPAWN_DATA.pack(0,10,20,30,*IDENTITY)),replace(spawn,data=aux.SPAWN_DATA.pack(200,float('nan'),20,30,*IDENTITY)),replace(spawn,data=aux.SPAWN_DATA.pack(200,10,20,30,*([0.]*12)))):
            with self.assertRaises(ValueError):aux.encode(invalid,self.room)
        ack=replace(spawn,kind=aux.SPAWN_ACK,peer=2,data=aux.ACK.pack(1,100,7))
        self.assertEqual(aux.decode(aux.encode(ack,self.room),self.room),ack)
        with self.assertRaises(ValueError):aux.encode(replace(ack,data=aux.ACK.pack(2,100,7)),self.room)
    def test_malformed_and_control_text_rejected(self):
        for data in [b'',b'\0',b'hello\nworld',b'\x7f',b'\xc0\xaf',b'\xed\xa0\x80',b'\xf4\x90\x80\x80',b'x'*513]:
            with self.assertRaises(ValueError):aux.encode(aux.Auxiliary(aux.CHAT,2,200,1,data),self.room)
        p=aux.encode(aux.Auxiliary(aux.CHAT,2,200,1,b'ok'),self.room)
        for packet,key in [(p[:-1],self.room),(p+b'x',self.room),(p,b'wrong room!!!!!!')]:
            with self.assertRaises(ValueError):aux.decode(packet,key)
    def test_relay_requires_registered_identity_and_does_not_refresh_pose(self):
        relay=Relay(self.room);a=('127.0.0.1',1);b=('127.0.0.1',2)
        p=Pose(1,100,1,4222,(10,20,30),IDENTITY)
        chat=aux.Auxiliary(aux.CHAT,2,200,1,b'hi')
        self.assertEqual(relay.receive(aux.encode(chat,self.room),b,0),[])
        relay.receive(encode(p,self.room),a,0)
        relay.receive(encode(replace(p,peer=2,stream=200),self.room),b,.1)
        self.assertEqual(relay.receive(aux.encode(chat,self.room),a,.2),[])
        raw=aux.encode(chat,self.room)
        self.assertEqual(relay.receive(raw,b,.2),[(a,raw)])
        relay.receive(raw,b,2.9)
        self.assertEqual(relay.peers[2].seen,.1)
        relay.expire(3.2);self.assertNotIn(2,relay.peers)
    def test_native_wire_validator_matches_utf8_rules(self):
        root=Path(__file__).resolve().parents[1] / "src"
        with tempfile.TemporaryDirectory() as directory:
            src=Path(directory)/'check.c';lib=Path(directory)/'check.so'
            src.write_text('#include "session/session_wire.h"\nint check(const unsigned char *s,unsigned n){return chat_text_valid(s,n);}\n')
            subprocess.run(['cc','-shared','-fPIC','-I',str(root),str(src),'-o',str(lib)],check=True,capture_output=True)
            fn=ctypes.CDLL(str(lib)).check;fn.argtypes=[ctypes.c_char_p,ctypes.c_uint];fn.restype=ctypes.c_int
            for text in ['hello','Привет','日本語','👋']:
                data=text.encode();self.assertEqual(fn(data,len(data)),1)
            for data in [b'',b'a\n',b'\xc0\xaf',b'\xed\xa0\x80',b'\xf4\x90\x80\x80',b'x'*513]:self.assertEqual(fn(data,len(data)),0)
