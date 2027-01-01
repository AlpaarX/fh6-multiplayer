"""Protocol-2 admission/control tests including actual UDP subprocess exchange."""
from dataclasses import replace
import hashlib
import hmac
import json
import os
from pathlib import Path
import re
import secrets
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

from server.auth import (AuthRelay, HELLO, ACCEPT, ENVELOPE, CONTROL, ACK, CLOSE,
                         SUPPORTED_BUILD, CAPABILITIES, CAPABILITIES_REPLY, CAP_SUPPORTED,
                         derive, envelope, open_envelope)
from server.config import load_config, ConfigError
from server.players import load_players, PlayersError
from server.protocol import pose_protocol as pose
from server.protocol import session_protocol as aux
from server.runtime import STATUS_REQUEST, STATUS_RESPONSE

ROOT=Path(__file__).resolve().parents[1]


def mac(key, body):
    return hmac.new(key, body, hashlib.sha256).digest()


class AuthTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.directory=Path(self.temp.name)
        self.config_path=self.directory/'server.ini'
        self.config_path.write_text((ROOT/'server/server.auth.example.ini').read_text())
        self.keys=[bytes([i])*32 for i in (11,22,33)]
        self.identities=[bytes([i])*16 for i in (1,2,3)]
        self.players=[{'identity':identity.hex(),'key_env':'FH6_TEST_KEY_'+str(i),'enabled':True}
                      for i,identity in enumerate(self.identities)]
        self.players_path=self.directory/'players.example.json'
        self.save_players()
        self.env=patch.dict(os.environ,{'FH6_TEST_KEY_'+str(i):key.hex() for i,key in enumerate(self.keys)})
        self.env.start();self.addCleanup(self.env.stop)
        self.config=load_config(self.config_path)
        self.relay=AuthRelay(self.config)

    def save_players(self):
        self.players_path.write_text(json.dumps({'schema':1,'players':self.players}))

    def hello(self,index=0,nonce=None,build=SUPPORTED_BUILD,protocol=2):
        return HELLO.pack(b'FH6HEL02',self.identities[index],nonce or bytes([index+40])*16,protocol,build)

    def proof(self,hello,challenge,key):
        self.assertEqual(len(challenge),72)
        self.assertEqual(challenge[:8],b'FH6CHL02')
        nonce,cookie=challenge[24:40],challenge[40:]
        return b'FH6PRF02'+hello[8:]+nonce+cookie+mac(key,b'FH6MP-client-v2'+hello+nonce+cookie)

    def handshake(self,index=0,address=None,now=0.):
        address=address or ('198.51.100.'+str(index+1),20000+index)
        hello=self.hello(index)
        outgoing=self.relay.receive(hello,address,now)
        challenge=next(data for target,data in outgoing if data.startswith(b'FH6CHL02'))
        proof=self.proof(hello,challenge,self.keys[index])
        outgoing=self.relay.receive(proof,address,now+.01)
        accepted=next(data for target,data in outgoing if data.startswith(b'FH6ACC02'))
        magic,cn,sn,sid,slot,epoch,room=ACCEPT.unpack(accepted[:-32])
        self.assertEqual(magic,b'FH6ACC02')
        self.assertEqual(accepted[-32:],mac(self.keys[index],b'FH6MP-server-v2'+accepted[:-32]))
        c2s=derive(self.keys[index],b'FH6MP-c2s-v2',cn,sn,sid)
        s2c=derive(self.keys[index],b'FH6MP-s2c-v2',cn,sn,sid)
        return {'address':address,'sid':sid,'slot':slot,'epoch':epoch,'room':room,
                'c2s':c2s,'s2c':s2c,'proof':proof,'accept':accepted,'sequence':0,'stream':900+index}

    def payload(self,client,sequence=1,kind=pose.POSE):
        return pose.encode(pose.Pose(client['slot'],client['stream'],sequence,4222,
                                     (1.,100.,2.),pose.IDENTITY,kind),client['room'])

    def send(self,client,payload,now=.1):
        client['sequence']+=1
        packet=envelope(client['c2s'],client['sid'],client['sequence'],payload)
        return self.relay.receive(packet,client['address'],now)

    def decode_replies(self,client,outgoing):
        return [open_envelope(client['s2c'],data,client['sid'],0)[1]
                for target,data in outgoing if target==client['address'] and data.startswith(b'FH6SEC02')]

    def test_supported_digest_matches_native(self):
        source=(ROOT/'src/native/process_support.h').read_text()
        block=source.split('expected_digest[32]',1)[1].split('};',1)[0]
        self.assertEqual(bytes(int(x,16) for x in re.findall('0x([a-fA-F0-9]{2})',block)),SUPPORTED_BUILD)

    def test_account_snapshot_is_bound_to_authenticated_identity_and_survives_restart(self):
        from server.protocol.account_protocol import REQUEST, HEADER
        from server.services.accounts import account_player_id
        client=self.handshake()
        request=REQUEST.pack(b'FH6ACQ01',b'n'*16)
        reply=self.decode_replies(client,self.send(client,request))[0]
        fields=HEADER.unpack(reply[:HEADER.size])
        self.assertEqual(fields[:4],(b'FH6ACV01',client['sid'],b'n'*16,0))
        self.assertEqual(fields[8].hex(),account_player_id(self.identities[0]))
        namespace=self.relay.account_namespace
        player=account_player_id(self.identities[0])
        self.relay.account_store.issue_reward(namespace,player,'44'*16,500,2500)
        self.relay.account_store.transact(namespace,player,'claim',
            {'request':'55'*16,'revision':0,'reward':'44'*16})
        old_room=client['room']
        self.relay=AuthRelay(load_config(self.config_path))
        client=self.handshake()
        self.assertNotEqual(client['room'],old_room)
        reply=self.decode_replies(client,self.send(client,request))[0]
        fields=HEADER.unpack(reply[:HEADER.size])
        self.assertEqual(fields[3:8],(1,500,2500,3,1000))
        self.assertEqual(self.relay.account_namespace,namespace)
        other=self.handshake(1,now=.2)
        reply=self.decode_replies(other,self.send(other,request,.3))[0]
        self.assertEqual(HEADER.unpack(reply[:HEADER.size])[3:6],(0,0,0))

    def test_account_request_rejects_target_override_plaintext_tamper_and_replay(self):
        from server.protocol.account_protocol import REQUEST
        client=self.handshake()
        request=REQUEST.pack(b'FH6ACQ01',b'n'*16)
        for payload in (request[:-1],request+self.identities[1],REQUEST.pack(b'FH6ACQ01',bytes(16))):
            self.assertFalse(self.send(client,payload))
        self.assertIsNone(self.relay.account_store)
        packet=envelope(client['c2s'],client['sid'],100,request)
        self.assertFalse(self.relay.receive(request,client['address'],.2))
        self.assertFalse(self.relay.receive(packet[:-1]+bytes([packet[-1]^1]),client['address'],.2))
        self.assertFalse(self.relay.receive(packet,('203.0.113.1',9),.2))
        self.assertIsNone(self.relay.account_store)
        self.assertEqual(len(self.decode_replies(client,self.relay.receive(packet,client['address'],.3))),1)
        self.assertFalse(self.relay.receive(packet,client['address'],.4))

    def test_account_storage_failure_returns_bound_unavailable(self):
        from server.protocol.account_protocol import REQUEST
        client=self.handshake()
        with patch('server.auth.persistent_namespace',side_effect=OSError('unavailable')):
            reply=self.decode_replies(client,self.send(client,REQUEST.pack(b'FH6ACQ01',b'n'*16)))[0]
        self.assertEqual(reply,b'FH6ACE01'+client['sid']+b'n'*16+struct.pack('<I',503))

    def test_layouts_match_contract(self):
        self.assertEqual((HELLO.size,ACCEPT.size,ENVELOPE.size,CONTROL.size,ACK.size),(76,84,36,100,44))
        self.assertEqual((CAPABILITIES.size,CAPABILITIES_REPLY.size),(36,40))

    def test_capabilities_before_stream_retry_is_idempotent_and_no_authority(self):
        client=self.handshake()
        session=self.relay.sessions[client['sid']]
        before=(session.created,session.auth_deadline,session.slot,session.stream,self.relay.revision)
        request=CAPABILITIES.pack(b'FH6CAP02',b'n'*16,1,3,3)
        for now in (.1,.4):
            replies=self.decode_replies(client,self.send(client,request,now))
            self.assertEqual(len(replies),1)
            self.assertEqual(CAPABILITIES_REPLY.unpack(replies[0]),(b'FH6CPO02',b'n'*16,1,CAP_SUPPORTED,3,0))
            self.assertEqual((session.created,session.auth_deadline,session.slot,session.stream,self.relay.revision),before)
            self.assertFalse(self.relay.legacy.peers)

    def test_capabilities_unknown_required_version_and_invalid_subset_explicit(self):
        client=self.handshake()
        # Bit16 is now implemented purchase support. Bit64 remains unknown:
        # requiring it refuses, while advertising it alone negotiates known bits.
        for supported,required,version,status in ((31,31,1,0),(31|64,31|64,1,1),
                (31|64,31,1,0),(3,3,2,2),(1,3,1,2),(1,1,1,0)):
            request=CAPABILITIES.pack(b'FH6CAP02',b'n'*16,version,supported,required)
            replies=self.decode_replies(client,self.send(client,request))
            self.assertEqual(CAPABILITIES_REPLY.unpack(replies[0]),
                             (b'FH6CPO02',b'n'*16,1,CAP_SUPPORTED,supported&CAP_SUPPORTED,status))
            self.assertEqual(self.relay.sessions[client['sid']].capabilities,
                             (supported&CAP_SUPPORTED) if not status else 0)

    def test_capabilities_malformed_source_tampering_and_replay_rejected(self):
        client=self.handshake()
        session=self.relay.sessions[client['sid']]
        request=CAPABILITIES.pack(b'FH6CAP02',b'n'*16,1,3,3)
        for payload in (request[:-1],request+b'!',CAPABILITIES.pack(b'FH6CAP02',bytes(16),1,3,3)):
            self.assertFalse(self.send(client,payload))
            self.assertEqual(session.receive_sequence,0)
        packet=envelope(client['c2s'],client['sid'],10,request)
        self.assertFalse(self.relay.receive(packet,('203.0.113.1',9),.2))
        self.assertFalse(self.relay.receive(packet[:-1]+bytes([packet[-1]^1]),client['address'],.2))
        self.assertFalse(self.relay.receive(request,client['address'],.2))
        self.assertEqual(session.receive_sequence,0)
        self.assertEqual(len(self.relay.receive(packet,client['address'],.3)),1)
        self.assertFalse(self.relay.receive(packet,client['address'],.4))
        self.assertEqual(session.receive_sequence,10)

    def test_success_retry_capacity_and_no_live_takeover(self):
        a=self.handshake()
        replay=self.relay.receive(a['proof'],a['address'],.1)
        self.assertIn((a['address'],a['accept']),replay)
        self.assertEqual(len(self.relay.sessions),1)
        self.assertFalse(self.relay.receive(self.hello(0,nonce=b'n'*16),('203.0.113.9',9),.2))
        b=self.handshake(1,now=.2)
        self.assertEqual({a['slot'],b['slot']},{1,2})
        hello=self.hello(2)
        challenge=self.relay.receive(hello,('198.51.100.3',20003),.3)[0][1]
        proof=self.proof(hello,challenge,self.keys[2])
        self.assertFalse(self.relay.receive(proof,('198.51.100.3',20003),.4))
        self.assertEqual(len(self.relay.sessions),2)

    def test_wrong_build_key_source_nonce_and_expired_challenge(self):
        address=('198.51.100.1',1)
        self.assertFalse(self.relay.receive(self.hello(build=b'x'*32),address,0))
        self.assertFalse(self.relay.receive(self.hello(protocol=1),address,.1))
        hello=self.hello()
        challenge=self.relay.receive(hello,address,.2)[0][1]
        proof=self.proof(hello,challenge,b'z'*32)
        self.assertFalse(self.relay.receive(proof,address,.3))
        good=self.proof(hello,challenge,self.keys[0])
        self.assertFalse(self.relay.receive(good,('198.51.100.2',1),.4))
        changed=bytearray(good);changed[76]^=1
        self.assertFalse(self.relay.receive(bytes(changed),address,.5))
        self.assertFalse(self.relay.receive(good,address,5.3))
        self.assertEqual(len(self.relay.sessions),0)

    def test_pending_and_rate_state_are_bounded(self):
        for i in range(400):
            address=('198.51.100.'+str(i%250+1),i+1000)
            hello=self.hello(nonce=i.to_bytes(16,'little'))
            self.relay.receive(hello,address,float(i//32))
        self.assertLessEqual(len(self.relay.challenges),256)
        self.assertLessEqual(len(self.relay.handshake_limit.sources),256)
        self.assertEqual(len(self.relay.sessions),0)

    def test_envelope_replay_reflection_source_tag_and_inner_binding(self):
        a=self.handshake()
        payload=self.payload(a)
        packet=envelope(a['c2s'],a['sid'],1,payload)
        self.relay.receive(packet,a['address'],.1)
        session=self.relay.sessions[a['sid']]
        seen=session.seen
        self.relay.receive(packet,a['address'],.2)
        self.assertEqual(session.seen,seen)
        high=envelope(a['c2s'],a['sid'],100,payload)
        damaged=high[:-1]+bytes([high[-1]^1])
        self.relay.receive(damaged,a['address'],.3)
        self.assertEqual(session.receive_sequence,1)
        self.relay.receive(high,('198.51.100.2',2),.3)
        self.assertEqual(session.receive_sequence,1)
        self.relay.receive(envelope(a['s2c'],a['sid'],2,payload),a['address'],.4)
        self.assertEqual(session.receive_sequence,1)
        wrong=pose.encode(pose.Pose(2,a['stream'],2,1,(0.,100.,0.),pose.IDENTITY),a['room'])
        self.send(a,wrong,.5)
        self.assertEqual(session.seen,seen)
        self.relay.receive(payload,a['address'],.6)
        self.assertEqual(session.seen,seen)
        a['sequence']=1
        self.send(a,self.payload(a,2),.7)
        self.assertEqual(session.receive_sequence,2)

    def test_world_control_alone_ack_heartbeat_and_leave_reservation(self):
        a=self.handshake()
        outgoing=self.send(a,self.payload(a),.1)
        states=[p for p in self.decode_replies(a,outgoing) if p.startswith(b'FH6CTL02')]
        self.assertEqual(len(states),1)
        _,epoch,revision,stream,flags,enabled,*transform=CONTROL.unpack(states[0])
        self.assertEqual((epoch,revision,stream,flags,enabled),(a['epoch'],1,a['stream'],0,0))
        self.assertEqual(len(self.decode_replies(a,self.relay.expire(.36))),1)
        ack=ACK.pack(b'FH6ACK02',epoch,revision,stream,1,0,0)
        self.send(a,ack,.4)
        self.assertTrue(self.relay.sessions[a['sid']].acknowledged)
        self.assertEqual(self.relay.expire(.8),[])
        self.assertTrue(self.relay.expire(1.4))
        self.send(a,self.payload(a,2,pose.LEAVE),1.5)
        self.assertNotIn(a['slot'],self.relay.legacy.peers)
        self.assertIn(a['sid'],self.relay.sessions)
        self.send(a,ack,2.)
        self.assertIn(a['sid'],self.relay.sessions)
        self.send(a,CLOSE,2.1)
        self.assertFalse(self.relay.sessions)

    def test_server_owned_spawn_and_no_peer_control_forwarding(self):
        self.relay=AuthRelay(replace(self.config,disable_ai=True,spawn=(5.,100.,6.,1.)))
        a,b=self.handshake(),self.handshake(1,now=.1)
        outgoing=self.send(a,self.payload(a),.2)
        state=next(p for p in self.decode_replies(a,outgoing) if p.startswith(b'FH6CTL02'))
        values=CONTROL.unpack(state)
        self.assertEqual(values[4:6],(1,1))
        self.assertEqual(values[6:9],(5.,100.,6.))
        pose.validate(pose.Pose(1,1,1,1,values[6:9],values[9:]))
        self.send(b,self.payload(b),.3)
        forged=aux.encode(aux.Auxiliary(aux.WORLD_RULES,a['slot'],a['stream'],5,aux.WORLD_POLICY.pack(1,0,1,b['stream'])),a['room'])
        outgoing=self.send(a,forged,.4)
        self.assertFalse(any(p.startswith(aux.MAGIC) for p in self.decode_replies(b,outgoing)))
        bad_ack=ACK.pack(b'FH6ACK02',a['epoch'],1,a['stream'],1,0,1)
        self.send(a,bad_ack,.5)
        self.assertFalse(self.relay.sessions[a['sid']].acknowledged)
        good_ack=ACK.pack(b'FH6ACK02',a['epoch'],1,a['stream'],1,1,1)
        self.send(a,good_ack,.6)
        self.assertTrue(self.relay.sessions[a['sid']].acknowledged)

    def test_idle_absolute_revocation_and_bad_reload_fail_closed(self):
        a=self.handshake()
        self.relay.expire(3.02)
        self.assertNotIn(a['sid'],self.relay.sessions)
        self.relay=AuthRelay(self.config)
        a=self.handshake(now=10.)
        self.relay.sessions[a['sid']].seen=609.
        self.relay.expire(610.01)
        self.assertNotIn(a['sid'],self.relay.sessions)
        self.relay=AuthRelay(self.config)
        a=self.handshake(now=20.)
        self.players[0]['enabled']=False;self.save_players()
        self.relay.expire(21.1)
        self.assertNotIn(a['sid'],self.relay.sessions)
        self.players[0]['enabled']=True;self.save_players()
        self.relay=AuthRelay(self.config)
        a=self.handshake(now=30.)
        self.players_path.write_text('{invalid')
        self.relay.expire(31.1)
        self.assertNotIn(a['sid'],self.relay.sessions)

    def test_strict_players_config_and_no_downgrade(self):
        self.config_path.write_text(self.config_path.read_text().replace('mode = authenticated','mode = legacy'))
        with self.assertRaisesRegex(ConfigError,'access.mode'):load_config(self.config_path)
        self.players_path.write_text('{"schema":1,"schema":1,"players":[]}')
        with self.assertRaises(PlayersError):load_players(self.players_path)
        self.players_path.write_text('['*2000+'0'+']'*2000)
        with self.assertRaises(PlayersError):load_players(self.players_path)
        self.players_path.write_text('{\"schema\":'+ '9'*5000+',\"players\":[]}')
        with self.assertRaises(PlayersError):load_players(self.players_path)
        self.players[0]['extra']='invalid';self.save_players()
        with self.assertRaises(PlayersError):load_players(self.players_path)

    def test_reused_player_keys_are_rejected(self):
        with patch.dict(os.environ, {'FH6_TEST_KEY_1':self.keys[0].hex()}):
            with self.assertRaisesRegex(PlayersError, 'distinct keys'):
                load_players(self.players_path)
        self.players[1]['key_env']=self.players[0]['key_env'];self.save_players()
        with self.assertRaisesRegex(PlayersError, 'distinct key_env'):
            load_players(self.players_path)

    def test_actual_udp_authenticated_exchange_and_secure_close(self):
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as reservation:
            reservation.bind(('127.0.0.1',0));port=reservation.getsockname()[1]
        log=self.directory/'server.log'
        with log.open('w') as stream:
            child=subprocess.Popen([sys.executable,'-m','server','--config',str(self.config_path),'--port',str(port)],cwd=ROOT,stdout=stream,stderr=stream)
        def stop():
            if child.poll() is None:child.terminate();child.wait(timeout=5)
        self.addCleanup(stop)
        deadline=time.monotonic()+5
        while 'server_ready' not in log.read_text() and child.poll() is None and time.monotonic()<deadline:time.sleep(.02)
        self.assertIn('server_ready',log.read_text())
        address=('127.0.0.1',port)
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
            client.bind(('127.0.0.1',0));client.settimeout(2)
            hello=self.hello();client.sendto(hello,address)
            challenge=client.recvfrom(2048)[0]
            proof=self.proof(hello,challenge,self.keys[0]);client.sendto(proof,address)
            accepted=client.recvfrom(2048)[0]
            self.assertEqual(len(accepted),116)
            _,cn,sn,sid,slot,epoch,room=ACCEPT.unpack(accepted[:-32])
            self.assertEqual(accepted[-32:],mac(self.keys[0],b'FH6MP-server-v2'+accepted[:-32]))
            c2s=derive(self.keys[0],b'FH6MP-c2s-v2',cn,sn,sid)
            s2c=derive(self.keys[0],b'FH6MP-s2c-v2',cn,sn,sid)
            payload=pose.encode(pose.Pose(slot,900,1,4222,(1.,100.,2.),pose.IDENTITY),room)
            client.sendto(envelope(c2s,sid,1,payload),address)
            sequence,state=open_envelope(s2c,client.recvfrom(2048)[0],sid,0)
            self.assertEqual(CONTROL.unpack(state)[1:4],(epoch,1,900))
            client.sendto(envelope(c2s,sid,2,ACK.pack(b'FH6ACK02',epoch,1,900,1,0,0)),address)
            # A second independent socket/identity exercises real secure relay delivery.
            with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as second:
                second.bind(('127.0.0.1',0));second.settimeout(2)
                hello2=self.hello(1);second.sendto(hello2,address)
                challenge2=second.recvfrom(2048)[0]
                second.sendto(self.proof(hello2,challenge2,self.keys[1]),address)
                accepted2=second.recvfrom(2048)[0]
                _,cn2,sn2,sid2,slot2,epoch2,room2=ACCEPT.unpack(accepted2[:-32])
                self.assertEqual(accepted2[-32:],mac(self.keys[1],b'FH6MP-server-v2'+accepted2[:-32]))
                c2s2=derive(self.keys[1],b'FH6MP-c2s-v2',cn2,sn2,sid2)
                s2c2=derive(self.keys[1],b'FH6MP-s2c-v2',cn2,sn2,sid2)
                payload2=pose.encode(pose.Pose(slot2,901,1,1215,(4.,100.,5.),pose.IDENTITY),room2)
                second.sendto(envelope(c2s2,sid2,1,payload2),address)
                delivered=[]
                for receiver,key,session_id in ((client,s2c,sid),(second,s2c2,sid2)):
                    for attempt in range(10):
                        _,body=open_envelope(key,receiver.recvfrom(2048)[0],session_id,0)
                        if body.startswith(pose.MAGIC):
                            delivered.append(pose.decode(body,room).peer);break
                self.assertEqual(delivered,[slot2,slot])
                second.sendto(envelope(c2s2,sid2,2,CLOSE),address)
            client.sendto(envelope(c2s,sid,3,CLOSE),address)
            nonce=secrets.token_bytes(16);client.sendto(STATUS_REQUEST+nonce,address)
            while True:
                reply=client.recvfrom(2048)[0]
                if reply.startswith(STATUS_RESPONSE):break
            self.assertEqual(reply[8:24],nonce)
            self.assertEqual(json.loads(reply[24:])['players'],0)
        child.send_signal(signal.SIGTERM);self.assertEqual(child.wait(timeout=5),0)
        for key in self.keys:self.assertNotIn(key.hex(),log.read_text())


if __name__=='__main__':unittest.main()
