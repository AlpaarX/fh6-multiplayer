import math
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import socket
import unittest
from dataclasses import replace
from pose_protocol import Pose, IDENTITY, WIRE, LEAVE, encode, decode
from pose_relay import Relay


class NetworkTests(unittest.TestCase):
    room = b'0123456789abcdef'
    p = Pose(1, 100, 1, 123, (10., 20., 30.), IDENTITY)
    a, b = ('127.0.0.1', 10001), ('127.0.0.1', 10002)

    def data(self, p=None):
        return encode(p or self.p, self.room)

    def test_roundtrip_and_wrong_room_size_magic(self):
        self.assertEqual(WIRE.size, 112)
        self.assertEqual(decode(self.data(), self.room), self.p)
        for raw, room in ((self.data()[:-1], self.room), (b'!' + self.data()[1:], self.room),
                          (self.data(), b'x'*16)):
            with self.assertRaises(ValueError):
                decode(raw, room)

    def test_timestamp_roundtrip_validation_and_legacy_recipient_downgrade(self):
        timed=replace(self.p,sampled_us=9_000_000_000)
        self.assertEqual(len(self.data(timed)),120)
        self.assertEqual(decode(self.data(timed),self.room),timed)
        for timestamp in (-1,2**53+1,1.5):
            with self.assertRaises(ValueError):self.data(replace(timed,sampled_us=timestamp))
        with self.assertRaises(ValueError):decode(self.data()+bytes(8),self.room)
        relay=Relay(self.room)
        relay.receive(self.data(timed),self.a,0)
        old=replace(self.p,peer=2,stream=200)
        out=relay.receive(self.data(old),self.b,.1)
        cached=next(data for address,data in out if address==self.b)
        self.assertEqual(len(cached),112)
        self.assertEqual(decode(cached,self.room).sampled_us,0)
        new=replace(old,sequence=2,sampled_us=8_000_000_000)
        out=relay.receive(self.data(new),self.b,.2)
        self.assertEqual(len(out[0][1]),120)
        self.assertEqual(decode(out[0][1],self.room),new)

    def test_engine_extension_roundtrip_validation_and_legacy_downgrade(self):
        engine=replace(self.p,sampled_us=12345,engine_rpm=4500.,engine_running=True)
        wire=self.data(engine)
        self.assertEqual(len(wire),132)
        self.assertEqual(decode(wire,self.room),engine)
        for bad in (replace(engine,engine_rpm=math.nan),replace(engine,engine_rpm=-1),
                    replace(engine,engine_rpm=30001),replace(engine,sampled_us=0),
                    replace(engine,engine_running=2)):
            with self.assertRaises(ValueError):self.data(bad)
        for bad in (wire[:-1],wire[:120]+b"BAD!"+wire[124:],wire[:128]+bytes([2,0,0,0])):
            with self.assertRaises(ValueError):decode(bad,self.room)
        relay=Relay(self.room)
        relay.receive(wire,self.a,0)
        old=replace(self.p,peer=2,stream=200,sampled_us=12)
        out=relay.receive(self.data(old),self.b,.1)
        self.assertEqual(len(next(data for address,data in out if address==self.b)),120)
        capable=replace(old,sequence=2,engine_rpm=1500.,engine_running=True)
        out=relay.receive(self.data(capable),self.b,.2)
        self.assertEqual(decode(out[0][1],self.room),capable)
        off=replace(engine,sequence=2,engine_rpm=0.,engine_running=False)
        out=relay.receive(self.data(off),self.a,.3)
        self.assertEqual(decode(out[0][1],self.room),off)
        # A legacy sender has no engine state; never replay cached RPM for it.
        out=relay.receive(self.data(replace(old,sequence=3)),self.b,.4)
        self.assertIsNone(decode(out[0][1],self.room).engine_rpm)

    def test_wheel_packet_roundtrip_bounds_and_engine_only_downgrade(self):
        full=replace(self.p,sampled_us=456,engine_rpm=2500.,engine_running=True,
                     wheel_phase=(1.,2.,-1.,-2.),wheel_speed=(10.,20.,30.,40.),steering=.25)
        self.assertEqual(len(self.data(full)),172)
        self.assertEqual(decode(self.data(full),self.room),full)
        for bad in (replace(full,steering=2),replace(full,wheel_phase=(math.nan,0,0,0)),
                    replace(full,wheel_speed=(2001,0,0,0)),replace(full,engine_rpm=None)):
            with self.assertRaises(ValueError):self.data(bad)
        relay=Relay(self.room);relay.receive(self.data(full),self.a,0)
        engine_only=replace(self.p,peer=2,stream=200,sampled_us=123,engine_rpm=1000.,engine_running=True)
        out=relay.receive(self.data(engine_only),self.b,.1)
        packet=next(data for address,data in out if address==self.b)
        self.assertEqual(len(packet),132);self.assertIsNone(decode(packet,self.room).wheel_phase)
        wheel_peer=replace(full,peer=2,stream=200,sequence=2)
        out=relay.receive(self.data(wheel_peer),self.b,.2)
        self.assertEqual(decode(out[0][1],self.room),wheel_peer)

    def test_transform_rejection(self):
        for pose in (replace(self.p, position=(math.nan, 0, 0)), replace(self.p, position=(0,-1250,0)),
                     replace(self.p, basis=(-1., *IDENTITY[1:])), replace(self.p, basis=(2., *IDENTITY[1:]))):
            with self.assertRaises(ValueError):
                self.data(pose)

    def test_two_peers_cached_pose_no_self_echo(self):
        relay = Relay(self.room)
        self.assertEqual(relay.receive(self.data(), self.a, 0), [])
        other = replace(self.p, peer=2, stream=200)
        out = relay.receive(self.data(other), self.b, .1)
        self.assertEqual(set(address for address, _ in out), {self.a, self.b})
        out = relay.receive(self.data(replace(other, sequence=2)), self.b, .2)
        self.assertEqual([address for address, _ in out], [self.a])
        self.assertEqual(relay.receive(self.data(replace(other, peer=3)), ('127.0.0.1', 3), .3), [])
        self.assertEqual(len(relay.peers), 2)

    def test_remote_model_change_keeps_same_peer_and_stream(self):
        relay = Relay(self.room)
        relay.receive(self.data(), self.a, 0)
        other = replace(self.p, peer=2, stream=200, car_id=342)
        relay.receive(self.data(other), self.b, .1)
        changed = replace(other, sequence=2, car_id=3629)
        deliveries = relay.receive(self.data(changed), self.b, .2)
        self.assertEqual(len(deliveries), 1)
        destination, payload = deliveries[0]
        self.assertEqual(destination, self.a)
        self.assertEqual(decode(payload, self.room), changed)
        self.assertEqual(set(relay.peers), {1, 2})

    def test_replay_identity_takeover_and_leave(self):
        relay = Relay(self.room)
        relay.receive(self.data(), self.a, 0)
        other = replace(self.p, peer=2, stream=200)
        relay.receive(self.data(other), self.b, .1)
        for p, address in ((other, self.b), (replace(other, sequence=2), self.a),
                           (replace(other, stream=201, sequence=2), self.b)):
            self.assertEqual(relay.receive(self.data(p), address, .2), [])
        bye = replace(other, sequence=2, kind=LEAVE)
        out = relay.receive(self.data(bye), self.b, .3)
        self.assertEqual(decode(out[0][1], self.room), bye)
        self.assertEqual(set(relay.peers), {1})
        self.assertTrue(relay.receive(self.data(replace(other, stream=201)), self.b, .4))

    def test_expiry_forwards_newer_leave(self):
        relay = Relay(self.room)
        relay.receive(self.data(), self.a, 0)
        other = replace(self.p, peer=2, stream=200)
        relay.receive(self.data(other), self.b, 1)
        out = relay.expire(3.1)
        self.assertEqual(out[0][0], self.b)
        bye = decode(out[0][1], self.room)
        self.assertEqual((bye.peer, bye.sequence, bye.kind), (1, 2, LEAVE))

    def test_real_loopback_delivery(self):
        relay = Relay(self.room)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as server, \
             socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as first, \
             socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as second:
            server.bind(('127.0.0.1', 0));server.settimeout(1)
            for sock, pose in ((first, self.p), (second, replace(self.p, peer=2, stream=200))):
                sock.settimeout(1);sock.sendto(self.data(pose), server.getsockname())
                raw, addr = server.recvfrom(2048)
                for destination, data in relay.receive(raw, addr, 0):
                    server.sendto(data, destination)
            self.assertEqual(decode(first.recv(2048), self.room).peer, 2)
            self.assertEqual(decode(second.recv(2048), self.room).peer, 1)

    def test_demo_peer_jitter_delivers_timed_source_samples_over_udp(self):
        with tempfile.TemporaryDirectory() as directory, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as server, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
            anchor=Path(directory)/'anchor.json'
            anchor.write_text(json.dumps({'position':[0,10,0],'basis':IDENTITY,'car_id':4222}))
            server.bind(('127.0.0.1',0));server.setblocking(False)
            client.bind(('127.0.0.1',0));client.setblocking(False)
            relay=Relay(self.room)
            client.sendto(self.data(replace(self.p,sampled_us=1_000_000_000)),server.getsockname())
            command=[sys.executable,str(Path(__file__).resolve().parents[1]/'tools/pose_demo_peer.py'),'--room',self.room.hex(),'--port',str(server.getsockname()[1]),'--anchor',str(anchor),'--seconds','2','--packet-jitter']
            process=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            received=[];end=time.monotonic()+6
            try:
                while time.monotonic()<end:
                    now=time.monotonic()
                    try:
                        while True:
                            raw,address=server.recvfrom(2048)
                            for destination,data in relay.receive(raw,address,now):server.sendto(data,destination)
                    except BlockingIOError:pass
                    try:
                        while True:
                            p=decode(client.recv(2048),self.room)
                            received.append((time.monotonic(),p))
                    except BlockingIOError:pass
                    if process.poll() is not None:break
                    time.sleep(.001)
                output=process.communicate(timeout=2)[0]
                self.assertEqual(process.returncode,0,output.decode())
                poses=[(arrival,p) for arrival,p in received if p.kind!=LEAVE]
                self.assertGreater(len(poses),30)
                self.assertTrue(all(p.sampled_us for _,p in poses))
                self.assertTrue(any(b[0]-a[0]<.01 for a,b in zip(poses,poses[1:])))
                intervals=[b[1].sampled_us-a[1].sampled_us for a,b in zip(poses,poses[1:]) if b[1].sequence==a[1].sequence+1]
                self.assertGreater(sum(30_000<delta<80_000 for delta in intervals),25)
            finally:
                if process.poll() is None:process.terminate();process.wait()

    def test_follow_peer_echoes_actual_driving_poses_and_preserves_source_time(self):
        with tempfile.TemporaryDirectory() as directory, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as server, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
            anchor=Path(directory)/'anchor.json'
            anchor.write_text(json.dumps({'position':[0,10,0],'basis':IDENTITY,'car_id':3917}))
            server.bind(('127.0.0.1',0));server.setblocking(False)
            client.bind(('127.0.0.1',0));client.setblocking(False)
            relay=Relay(self.room)
            command=[sys.executable,str(Path(__file__).resolve().parents[1]/'tools/pose_demo_peer.py'),'--room',self.room.hex(),'--port',str(server.getsockname()[1]),'--anchor',str(anchor),'--seconds','2','--packet-jitter','--follow-player']
            process=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            sent={};received=[];start=time.monotonic();next_source=start;sequence=0
            try:
                while time.monotonic()-start<6:
                    now=time.monotonic()
                    if now>=next_source:
                        next_source+=.05;sequence+=1
                        source=replace(self.p,sequence=sequence,position=(sequence*3.,10.,0.),sampled_us=9_000_000_000+sequence*50_000)
                        sent[source.sampled_us]=source
                        client.sendto(self.data(source),server.getsockname())
                    try:
                        while True:
                            raw,address=server.recvfrom(2048)
                            for destination,data in relay.receive(raw,address,now):server.sendto(data,destination)
                    except BlockingIOError:pass
                    try:
                        while True:received.append(decode(client.recv(2048),self.room))
                    except BlockingIOError:pass
                    if process.poll() is not None:break
                    time.sleep(.001)
                output=process.communicate(timeout=2)[0]
                self.assertEqual(process.returncode,0,output.decode())
                echoes=[p for p in received if p.kind!=LEAVE and p.sampled_us!=1]
                self.assertGreater(len(echoes),25)
                for echo in echoes:
                    source=sent[echo.sampled_us]
                    self.assertEqual(echo.position,(source.position[0]+4,10.,12.))
                    self.assertEqual(echo.basis,source.basis)
                    self.assertEqual(echo.car_id,source.car_id)
                    self.assertNotEqual(echo.stream,source.stream)
                self.assertIn(b'SIMULATED_DRIVE_RESULT max_speed_kmh=216.000',output)
            finally:
                if process.poll() is None:process.terminate();process.wait()


if __name__ == '__main__':
    unittest.main()
