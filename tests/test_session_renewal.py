"""Authenticated renewal: logical long sessions and real UDP/lost-reply retries."""
import json
import os
from pathlib import Path
import socket
import threading
import unittest

from tests import test_authenticated_server as auth_tests
from server.auth import AuthRelay, ACK, CONTROL, RENEW, RENEWED, envelope, open_envelope
from server.protocol import pose_protocol as pose


class RenewalTests(unittest.TestCase):
    def setUp(self):
        # Reuse provisioning/admission helpers without collecting their test class twice.
        self.helper = auth_tests.AuthTests(methodName='runTest')
        self.helper.setUp()
        self.addCleanup(self.helper.doCleanups)
        self.relay = self.helper.relay
        self.client = self.helper.handshake()
        self.helper.send(self.client, self.helper.payload(self.client), .1)

    def packet(self, client, payload):
        client['sequence'] += 1
        return envelope(client['c2s'],client['sid'],client['sequence'],payload)

    def request(self, nonce, counter, now, client=None):
        client = self.client if client is None else client
        outgoing = self.relay.receive(self.packet(client,RENEW.pack(b'FH6REN02',nonce,counter)),client['address'],now)
        return [RENEWED.unpack(body) for body in self.helper.decode_replies(client,outgoing)
                if body.startswith(b'FH6RNO02')]

    def ack(self, client, now):
        flags=int(self.relay.config.disable_ai)
        payload=ACK.pack(b'FH6ACK02',client['epoch'],self.relay.revision,client['stream'],1,flags,1)
        return self.relay.receive(self.packet(client,payload),client['address'],now)

    def keep_alive(self, until, start=1, clients=None):
        clients = clients or [self.client]
        for now in range(start,until+1):
            for client in clients:
                self.ack(client,float(now))

    def test_wire_lengths_and_new_deadline_preserve_admission(self):
        self.assertEqual((RENEW.size,RENEWED.size),(32,36))
        self.keep_alive(30)
        session=self.relay.sessions[self.client['sid']]
        original=(session.created,session.session,session.slot,session.stream,self.relay.epoch,
                  self.relay.revision,session.incoming_key,session.outgoing_key)
        reply=self.request(b'n'*16,1,30.1)
        self.assertEqual(reply,[(b'FH6RNO02',b'n'*16,1,600000)])
        self.assertEqual(session.auth_deadline,630.1)
        self.assertEqual(session.renewed_at,30.1)
        self.assertEqual(original,(session.created,session.session,session.slot,session.stream,self.relay.epoch,
                                   self.relay.revision,session.incoming_key,session.outgoing_key))
        self.assertEqual((session.renewal_counter,session.renewal_nonce),(1,b'n'*16))

    def test_loss_retry_remaining_lifetime_and_no_duplicate_extension(self):
        self.keep_alive(540)
        first=self.request(b'a'*16,1,540.1)[0]
        deadline=self.relay.sessions[self.client['sid']].auth_deadline
        retry=self.request(b'a'*16,1,541.1)[0]
        self.assertEqual(first[3],600000)
        self.assertLessEqual(retry[3],599000)
        self.assertGreaterEqual(retry[3],598999)
        self.assertEqual(self.relay.sessions[self.client['sid']].auth_deadline,deadline)
        retry2=self.request(b'a'*16,1,541.5)[0]
        self.assertLess(retry2[3],retry[3])
        self.assertEqual(self.relay.sessions[self.client['sid']].auth_deadline,deadline)
        self.assertEqual(self.relay.challenges,{})

    def test_two_players_continue_across_600_and_1200_without_recreation(self):
        second=self.helper.handshake(1,now=.2)
        self.helper.send(second,self.helper.payload(second),.3)
        clients=[self.client,second]
        originals={c['sid']:(id(self.relay.sessions[c['sid']]),self.relay.sessions[c['sid']].created,
                              c['slot'],c['stream'],self.relay.epoch,self.relay.revision,
                              self.relay.sessions[c['sid']].incoming_key,self.relay.sessions[c['sid']].outgoing_key)
                   for c in clients}
        initial_outgoing={c['sid']:self.relay.sessions[c['sid']].send_sequence for c in clients}
        for now in range(1,1451):
            for client in clients:
                # Normal pose/ACK continue while control state remains unchanged.
                self.helper.send(client,self.helper.payload(client,now+2),float(now))
                self.ack(client,float(now)+.01)
                if now in (540,1080):
                    counter=1 if now==540 else 2
                    self.assertTrue(self.request(bytes([counter])*16,counter,float(now)+.02,client))
                self.assertIn(client['sid'],self.relay.sessions)
        self.assertEqual(len(self.relay.sessions),2)
        self.assertEqual(set(self.relay.legacy.peers),{1,2})
        for client in clients:
            session=self.relay.sessions[client['sid']]
            self.assertEqual(originals[client['sid']],(id(session),session.created,session.slot,session.stream,
                                                       self.relay.epoch,self.relay.revision,session.incoming_key,session.outgoing_key))
            self.assertEqual(session.renewal_counter,2)
            self.assertAlmostEqual(session.auth_deadline,1680.02)
            self.assertTrue(session.acknowledged)
            self.assertGreater(session.receive_sequence,2900)
            self.assertGreater(session.send_sequence,initial_outgoing[client['sid']])

    def test_no_extension_without_renewal_and_request_at_expiry_is_rejected(self):
        self.keep_alive(599)
        original=self.relay.sessions[self.client['sid']]
        self.assertEqual(original.auth_deadline,600.01)
        before=(original.seen,original.receive_sequence)
        self.assertFalse(self.request(b'n'*16,1,600.01))
        self.assertNotIn(self.client['sid'],self.relay.sessions)
        self.assertEqual((original.seen,original.receive_sequence),before)

    def test_invalid_requests_do_not_renew_authorization_idle_or_sequence(self):
        self.keep_alive(30)
        session=self.relay.sessions[self.client['sid']]
        baseline=(session.auth_deadline,session.seen,session.receive_sequence)
        invalid=[RENEW.pack(b'FH6REN02',b'\0'*16,1),
                 RENEW.pack(b'FH6REN02',b'a'*16,0),
                 RENEW.pack(b'FH6REN02',b'a'*16,2),
                 RENEW.pack(b'FH6REN02',b'a'*16,1)[:-1],
                 RENEW.pack(b'FH6REN02',b'a'*16,1)+b'x']
        for payload in invalid:
            self.relay.receive(self.packet(self.client,payload),self.client['address'],30.1)
            self.assertEqual((session.auth_deadline,session.seen,session.receive_sequence),baseline)
        self.assertTrue(self.request(b'a'*16,1,30.2))
        baseline=(session.auth_deadline,session.seen,session.receive_sequence)
        for nonce,counter in ((b'b'*16,1),(b'a'*16,0),(b'b'*16,3),(b'b'*16,2)):
            self.assertFalse(self.request(nonce,counter,30.3))
            self.assertEqual((session.auth_deadline,session.seen,session.receive_sequence),baseline)
        self.keep_alive(61,start=31)
        self.assertTrue(self.request(b'b'*16,2,61.1))
        baseline=(session.auth_deadline,session.seen,session.receive_sequence)
        self.assertFalse(self.request(b'a'*16,1,61.2))
        self.assertEqual((session.auth_deadline,session.seen,session.receive_sequence),baseline)

    def test_first_interval_bound_stream_idle_and_revocation(self):
        session=self.relay.sessions[self.client['sid']]
        self.assertFalse(self.request(b'a'*16,1,.2))
        self.assertEqual(session.auth_deadline,600.01)
        self.keep_alive(30)
        session.stream=0
        self.assertFalse(self.request(b'a'*16,1,30.1))
        session.stream=self.client['stream']
        # Valid traffic must not resurrect an idle session even before auth deadline.
        self.assertFalse(self.request(b'a'*16,1,33.1))
        self.assertNotIn(self.client['sid'],self.relay.sessions)
        self.helper.relay=self.relay=AuthRelay(self.helper.config)
        self.client=self.helper.handshake(now=40.)
        self.helper.send(self.client,self.helper.payload(self.client),40.1)
        self.helper.players[0]['enabled']=False;self.helper.save_players()
        self.assertFalse(self.request(b'a'*16,1,41.1))
        self.assertNotIn(self.client['sid'],self.relay.sessions)

    def test_outer_replay_reflection_source_and_invalid_tag_cannot_renew(self):
        self.keep_alive(30)
        session=self.relay.sessions[self.client['sid']]
        payload=RENEW.pack(b'FH6REN02',b'a'*16,1)
        packet=self.packet(self.client,payload)
        baseline=(session.auth_deadline,session.seen,session.receive_sequence)
        self.relay.receive(packet,('203.0.113.5',5),30.1)
        self.relay.receive(packet[:-1]+bytes([packet[-1]^1]),self.client['address'],30.1)
        reflected=envelope(self.client['s2c'],self.client['sid'],self.client['sequence'],payload)
        self.relay.receive(reflected,self.client['address'],30.1)
        self.assertEqual((session.auth_deadline,session.seen,session.receive_sequence),baseline)
        self.relay.receive(packet,self.client['address'],30.2)
        baseline=(session.auth_deadline,session.seen,session.receive_sequence)
        self.relay.receive(packet,self.client['address'],30.3)
        self.assertEqual((session.auth_deadline,session.seen,session.receive_sequence),baseline)

    def test_remaining_boundary_and_original_proof_retry_window(self):
        self.keep_alive(30)
        self.assertTrue(self.request(b'a'*16,1,30.1))
        session=self.relay.sessions[self.client['sid']]
        proof_replies=self.relay.receive(self.client['proof'],self.client['address'],30.2)
        self.assertFalse(any(data.startswith(b'FH6ACC02') for _,data in proof_replies))
        self.assertEqual(session.created,.01)
        self.keep_alive(630,start=31)
        reply=self.request(b'a'*16,1,630.0999)
        self.assertEqual(reply[0][3],1)
        self.assertEqual(session.auth_deadline,630.1)
        self.assertFalse(self.request(b'a'*16,1,630.1))
        self.assertNotIn(self.client['sid'],self.relay.sessions)

    def test_exhausted_renewal_acceptance_removes_only_that_session(self):
        second=self.helper.handshake(1,now=.2)
        self.helper.send(second,self.helper.payload(second),.3)
        self.keep_alive(30,clients=[self.client,second])
        session=self.relay.sessions[self.client['sid']]
        session.send_sequence=2**64-1
        self.assertFalse(self.request(b'a'*16,1,30.1))
        self.assertEqual(session.send_sequence,2**64-1)
        self.assertNotIn(self.client['sid'],self.relay.sessions)
        self.assertIn(second['sid'],self.relay.sessions)
        self.ack(second,30.2)
        self.assertEqual(self.relay.sessions[second['sid']].seen,30.2)

    def test_exhausted_control_and_direct_wrap_never_throw_or_reset(self):
        second=self.helper.handshake(1,now=.2)
        self.helper.send(second,self.helper.payload(second),.3)
        self.keep_alive(30,clients=[self.client,second])
        session=self.relay.sessions[self.client['sid']]
        session.send_sequence=2**64-1
        packets=self.relay.expire(31.)
        self.assertTrue(all(packet is not None for packet in packets))
        self.assertEqual(session.send_sequence,2**64-1)
        self.assertNotIn(self.client['sid'],self.relay.sessions)
        other=self.relay.sessions[second['sid']]
        self.assertEqual(other.auth_deadline,600.21)
        other.send_sequence=2**64-1
        self.assertIsNone(self.relay.wrap(other,b'FH6BYE02'))
        self.assertEqual(other.send_sequence,2**64-1)
        self.assertEqual(other.auth_deadline,0.)
        self.relay.expire(31.1)
        self.assertFalse(self.relay.sessions)

    def test_real_udp_renewal_lost_response_and_retry_preserve_session(self):
        # A logical server clock drives real UDP sockets; no ten-minute wall wait.
        relay=AuthRelay(self.helper.config)
        clock=[1000.]
        stopped=threading.Event()
        errors=[]
        sock=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
        sock.bind(('127.0.0.1',0));sock.settimeout(.1)
        address=sock.getsockname()
        def serve():
            try:
                while not stopped.is_set():
                    try:data,source=sock.recvfrom(2048)
                    except socket.timeout:continue
                    for target,reply in relay.receive(data,source,clock[0]):sock.sendto(reply,target)
            except BaseException as error:errors.append(error)
        worker=threading.Thread(target=serve,daemon=True);worker.start()
        def finish():
            stopped.set();worker.join(2);sock.close()
        self.addCleanup(finish)
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
            client.bind(('127.0.0.1',0));client.settimeout(2)
            hello=self.helper.hello();client.sendto(hello,address)
            challenge=client.recvfrom(2048)[0]
            client.sendto(self.helper.proof(hello,challenge,self.helper.keys[0]),address)
            acceptance=client.recvfrom(2048)[0]
            from server.auth import ACCEPT,derive
            _,cn,sn,sid,slot,epoch,room=ACCEPT.unpack(acceptance[:-32])
            c2s=derive(self.helper.keys[0],b'FH6MP-c2s-v2',cn,sn,sid)
            s2c=derive(self.helper.keys[0],b'FH6MP-s2c-v2',cn,sn,sid)
            outer=[0]
            def exchange(payload,prefix,now):
                clock[0]=now;outer[0]+=1
                client.sendto(envelope(c2s,sid,outer[0],payload),address)
                while True:
                    _,body=open_envelope(s2c,client.recvfrom(2048)[0],sid,0)
                    if body.startswith(prefix):return body
            value=pose.encode(pose.Pose(slot,500,1,4222,(1.,100.,2.),pose.IDENTITY),room)
            state=exchange(value,b'FH6CTL02',1000.1)
            _,_,revision,stream,*_=CONTROL.unpack(state)
            for now in range(1001,1031):
                ack=ACK.pack(b'FH6ACK02',epoch,revision,stream,0,0,0)
                exchange(ack,b'FH6CTL02',float(now))
            nonce=os.urandom(16);request=RENEW.pack(b'FH6REN02',nonce,1)
            # Consume then deliberately discard the initial acceptance (simulate loss).
            first=RENEWED.unpack(exchange(request,b'FH6RNO02',1030.1))
            session=relay.sessions[sid]
            deadline=session.auth_deadline
            retry=RENEWED.unpack(exchange(request,b'FH6RNO02',1031.1))
            self.assertEqual(first,(b'FH6RNO02',nonce,1,600000))
            self.assertEqual(retry[:3],first[:3])
            self.assertLessEqual(retry[3],599000)
            self.assertEqual(session.auth_deadline,deadline)
            self.assertEqual((session.session,session.slot,session.stream,session.created),(sid,slot,500,1000.))
            self.assertEqual(session.receive_sequence,outer[0])
        self.assertFalse(errors)


if __name__=='__main__':unittest.main()
