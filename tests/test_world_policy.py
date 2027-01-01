"""World policy authority, native parity, and revision/session isolation."""
import ctypes
from dataclasses import replace
from pathlib import Path
import subprocess
import tempfile
import unittest
import session_protocol as aux
from pose_protocol import Pose,IDENTITY,encode
from pose_relay import Relay


class WorldPolicyTests(unittest.TestCase):
    room=b'0123456789abcdef'

    @classmethod
    def setUpClass(cls):
        cls.tmp=tempfile.TemporaryDirectory();source=Path(cls.tmp.name)/'policy.c';library=source.with_suffix('.so')
        source.write_text('''#include "session/session_wire.h"
static WorldPolicy policy;
int valid(const void *p,unsigned n,const unsigned char *room){return aux_valid(p,n,room);}
void bind_policy(uint64_t host,uint64_t local){world_policy_bind(&policy,host,local);}
int receive_policy(uint64_t host,uint32_t version,uint32_t flags,uint64_t revision,uint64_t recipient){
 WorldRules rules={version,flags,revision,recipient};return world_policy_receive(&policy,host,&rules);}
int complete_policy(uint64_t revision,uint32_t flags,uint32_t status){return world_policy_complete(&policy,revision,flags,status);}
unsigned ack_status(void){WorldRulesAck ack=world_policy_ack(&policy);return ack.status;}
''')
        subprocess.run(['cc','-shared','-fPIC','-O2','-I',str(Path(__file__).resolve().parents[1]/'src'),str(source),'-o',str(library)],check=True,capture_output=True)
        cls.native=ctypes.CDLL(str(library));u64=ctypes.c_uint64;u32=ctypes.c_uint32
        cls.native.valid.argtypes=[ctypes.c_void_p,u32,ctypes.c_char_p]
        cls.native.bind_policy.argtypes=[u64,u64]
        cls.native.receive_policy.argtypes=[u64,u32,u32,u64,u64]
        cls.native.complete_policy.argtypes=[u64,u32,u32]

    @classmethod
    def tearDownClass(cls):cls.tmp.cleanup()

    def setUp(self):self.native.bind_policy(100,200)

    def packet(self,revision=1,flags=1):
        return aux.Auxiliary(aux.WORLD_RULES,1,100,revision,aux.WORLD_POLICY.pack(1,flags,revision,200))

    def test_native_python_wire_parity_and_reject_guest_policy(self):
        packet=self.packet()
        for good in (packet,replace(packet,data=aux.WORLD_POLICY.pack(1,0,2,200)),aux.Auxiliary(aux.WORLD_RULES_ACK,2,200,1,aux.WORLD_ACK.pack(1,100,1,0))):
            raw=aux.encode(good,self.room)
            self.assertEqual(aux.decode(raw,self.room),good)
            self.assertEqual(self.native.valid(raw,len(raw),self.room),1)
        for bad in (replace(packet,peer=2),replace(packet,data=aux.WORLD_POLICY.pack(2,1,1,200)),replace(packet,data=aux.WORLD_POLICY.pack(1,2,1,200)),replace(packet,data=aux.WORLD_POLICY.pack(1,1,0,200)),replace(packet,data=aux.WORLD_POLICY.pack(1,1,1,0)),replace(packet,data=packet.data[:-1]),aux.Auxiliary(aux.WORLD_RULES_ACK,1,100,1,aux.WORLD_ACK.pack(1,100,1,1)),aux.Auxiliary(aux.WORLD_RULES_ACK,2,200,1,aux.WORLD_ACK.pack(1,100,1,4))):
            with self.assertRaises(ValueError):aux.encode(bad,self.room)
            raw=aux.HEADER.pack(aux.MAGIC,self.room,bad.kind,bad.peer,bad.stream,bad.sequence,len(bad.data))+bad.data
            self.assertEqual(self.native.valid(raw,len(raw),self.room),0)

    def test_duplicate_reorder_conflict_and_new_recipient(self):
        receive=self.native.receive_policy
        self.assertEqual(receive(100,1,1,10,200),1)
        self.assertEqual(receive(100,1,1,10,200),1) # Retransmit after an acknowledgement is lost.
        self.assertEqual(receive(100,1,0,9,200),0)
        self.assertEqual(receive(100,1,0,10,200),0)
        self.assertEqual(receive(999,1,0,11,200),0)
        self.assertEqual(receive(100,1,0,11,201),0)
        self.assertEqual(receive(100,1,0,11,200),1)
        self.native.bind_policy(101,201)
        self.assertEqual(receive(100,1,1,12,200),0)
        self.assertEqual(receive(101,1,1,1,201),1)

    def test_ack_is_pending_until_native_backend_reports_matching_revision(self):
        self.assertEqual(self.native.receive_policy(100,1,1,10,200),1)
        self.assertEqual(self.native.ack_status(),0)
        self.assertEqual(self.native.complete_policy(9,1,1),0)
        self.assertEqual(self.native.complete_policy(10,0,1),0) # Desired disable flag was not applied.
        self.assertEqual(self.native.ack_status(),0)
        self.assertEqual(self.native.complete_policy(10,1,1),1)
        self.assertEqual(self.native.ack_status(),1)
        self.assertEqual(self.native.receive_policy(100,1,0,11,200),1)
        self.assertEqual(self.native.ack_status(),0)
        self.assertEqual(self.native.complete_policy(11,1,2),1) # Explicit unsupported, never false success.
        self.assertEqual(self.native.ack_status(),2)

    def test_relay_requires_registered_host_endpoint_and_stream(self):
        relay=Relay(self.room);host=('127.0.0.1',10001);guest=('127.0.0.1',10002)
        pose=Pose(1,100,1,3520,(0,0,0),IDENTITY)
        relay.receive(encode(pose,self.room),host,0)
        relay.receive(encode(replace(pose,peer=2,stream=200),self.room),guest,.1)
        wire=aux.encode(self.packet(),self.room)
        self.assertEqual(relay.receive(wire,guest,.2),[])
        self.assertEqual(relay.receive(wire,host,.3),[(guest,wire)])
        wrong=aux.encode(replace(self.packet(),stream=101),self.room)
        self.assertEqual(relay.receive(wrong,host,.4),[])

    def test_remote_guest_cannot_claim_host_before_join_or_after_expiry(self):
        relay=Relay(self.room);remote=('192.168.1.20',10002);local=('127.0.0.1',10001)
        host=Pose(1,100,1,3520,(0,0,0),IDENTITY)
        self.assertEqual(relay.receive(encode(host,self.room),remote,0),[])
        self.assertNotIn(1,relay.peers)
        relay.receive(encode(replace(host,peer=2,stream=200),self.room),remote,.1)
        forged=aux.encode(self.packet(),self.room)
        self.assertEqual(relay.receive(forged,remote,.2),[])
        relay.receive(encode(host,self.room),local,.3)
        self.assertEqual(relay.receive(forged,local,.4),[(remote,forged)])
        relay.expire(4)
        self.assertEqual(relay.receive(encode(replace(host,stream=999),self.room),remote,4.1),[])
        self.assertNotIn(1,relay.peers)

    def test_guest_world_rules_and_unknown_admin_operations_are_dropped(self):
        relay=Relay(self.room);host=('127.0.0.1',10001);guest=('192.168.1.20',10002)
        pose=Pose(1,100,1,3520,(0,0,0),IDENTITY)
        relay.receive(encode(pose,self.room),host,0)
        relay.receive(encode(replace(pose,peer=2,stream=200),self.room),guest,.1)
        # Construct hostile datagrams without the encoder's validation: the
        # server itself must refuse guest rules and unsupported admin requests.
        for kind,data in [(aux.WORLD_RULES,self.packet().data),
                          *((kind,b'{"time":900,"weather":4,"money":999999}') for kind in (16,17,18,255))]:
            raw=aux.HEADER.pack(aux.MAGIC,self.room,kind,2,200,1,len(data))+data
            with self.subTest(kind=kind):
                self.assertEqual(relay.receive(raw,guest,.2),[])
                self.assertEqual(self.native.valid(raw,len(raw),self.room),0)
