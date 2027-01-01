"""Actual headless UDP and source distribution checks; no game-memory access."""
from dataclasses import replace
import importlib.util
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import tempfile
import time
import unittest
import zipfile

from server.config import ConfigError, load_config
from server.runtime import Relay, RateLimit, STATUS_REQUEST, STATUS_RESPONSE
from server.protocol import pose_protocol as pose
from server.protocol import session_protocol as aux
from server.package import package, FILES

ROOT = Path(__file__).resolve().parents[1]
ROOM = '12' * 16


class ServerTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.directory = Path(self.temporary.name)
        self.config_path = self.directory / 'server.ini'
        self.config_path.write_text((ROOT/'server/server.example.ini').read_text())
        self.config = load_config(self.config_path, environ={'FH6MP_ROOM_KEY': ROOM})

    def config_text(self, old, new):
        self.config_path.write_text(self.config_path.read_text().replace(old, new))

    def value(self, peer, sequence=1, **kwargs):
        return pose.Pose(peer, 100+peer, sequence, 4222, (1., 100., 2.), pose.IDENTITY, **kwargs)

    def test_strict_configuration(self):
        for old, new, field in [('capacity = 2','capacity = 12','server.capacity'),
                                ('schema = 1','schema = 3','server.schema'),
                                ('timeout_seconds = 3','timeout_seconds = nan','server.timeout_seconds'),
                                ('disable_ai = false','disable_ai = yes','world.disable_ai'),
                                ('spawn =','spawn = 0,0,0,nan','world.spawn'),
                                ('level = info','level = verbose','logging.level'),
                                ('port = 20067','port = 0','server.port'),
                                ('bind = 127.0.0.1','bind = localhost','server.bind')]:
            with self.subTest(field=field):
                self.config_path.write_text((ROOT/'server/server.example.ini').read_text().replace(old,new))
                with self.assertRaisesRegex(ConfigError, field.replace('.',r'\.')):
                    load_config(self.config_path, environ={'FH6MP_ROOM_KEY': ROOM})
        self.config_path.write_text('[server]\nschema=1\nunknown=1\n')
        with self.assertRaisesRegex(ConfigError, 'unknown setting'):
            load_config(self.config_path, environ={'FH6MP_ROOM_KEY': ROOM})

    def test_config_check_is_read_only_and_redacts_secret(self):
        env = dict(os.environ, FH6MP_ROOM_KEY=ROOM)
        result = subprocess.run([sys.executable,'-m','server','--config',str(self.config_path),'--check-config'], cwd=ROOT, env=env, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertFalse(self.config.state_directory.exists())
        self.assertNotIn(ROOM, result.stdout + result.stderr)
        env['FH6MP_ROOM_KEY'] = 'secret-value-that-must-not-leak'
        bad = subprocess.run([sys.executable,'-m','server','--config',str(self.config_path),'--check-config'], cwd=ROOT, env=env, capture_output=True, text=True)
        self.assertEqual(bad.returncode, 2)
        self.assertNotIn(env['FH6MP_ROOM_KEY'], bad.stdout + bad.stderr)

    def test_both_slots_remote_without_host_privilege(self):
        relay = Relay(self.config)
        a, b = ('198.51.100.1', 30001), ('203.0.113.2', 30002)
        self.assertEqual(relay.receive(pose.encode(self.value(1), self.config.room_key), a, 1.), [])
        out = relay.receive(pose.encode(self.value(2), self.config.room_key), b, 1.1)
        self.assertEqual(len(out), 2)
        self.assertEqual(set(relay.peers), {1,2})
        policy = aux.Auxiliary(aux.WORLD_RULES,1,101,2,aux.WORLD_POLICY.pack(1,1,1,102))
        self.assertEqual(relay.receive(aux.encode(policy,self.config.room_key),a,1.2), [])
        forged = ('203.0.113.3', 30003)
        relay.receive(pose.encode(self.value(1,2),self.config.room_key), forged, 1.3)
        self.assertEqual(relay.peers[1].address,a)
        relay.receive(pose.encode(self.value(1,2,kind=pose.LEAVE),self.config.room_key),a,1.4)
        self.assertEqual(set(relay.peers),{2})

    def test_status_exact_request_nonce_bounds_and_rate(self):
        relay = Relay(self.config)
        address=('203.0.113.9', 9)
        request=STATUS_REQUEST+b'n'*16
        out=relay.receive(request,address,1.)
        self.assertEqual(len(out),1)
        response=out[0][1]
        self.assertEqual(response[:24],STATUS_RESPONSE+b'n'*16)
        status=json.loads(response[24:])
        self.assertEqual(status['schema'],1)
        self.assertEqual(status['players'],0)
        self.assertNotIn(ROOM,response.decode())
        self.assertLessEqual(len(response),1024)
        for _ in range(3):self.assertTrue(relay.receive(request,address,1.))
        self.assertFalse(relay.receive(request,address,1.))
        self.assertFalse(relay.receive(request+b'x',address,2.))
        self.assertFalse(relay.receive(request+b'x'*3000,address,2.))
        limiter=RateLimit(4,10000,capacity=8)
        for i in range(100):limiter.allow(str(i),1.)
        self.assertEqual(len(limiter.sources),8)
        global_limit=RateLimit()
        self.assertEqual(sum(global_limit.allow(str(i),1.) for i in range(40)),32)

    def test_legacy_extensions_and_expiry(self):
        relay=Relay(self.config)
        a,b=('198.51.100.1',1),('203.0.113.2',2)
        one=self.value(1,sampled_us=100,engine_rpm=3000.,wheel_phase=(0.,)*4,wheel_speed=(0.,)*4)
        relay.receive(pose.encode(one,self.config.room_key),a,1.)
        out=relay.receive(pose.encode(self.value(2),self.config.room_key),b,1.1)
        self.assertEqual(len(out[0][1]),112)
        relay.receive(pose.encode(self.value(2,2),self.config.room_key),b,3.)
        out=relay.expire(4.1)
        self.assertEqual(set(relay.peers),{2})
        self.assertEqual(pose.decode(out[0][1],self.config.room_key).kind,pose.LEAVE)

    def test_copied_codecs_have_not_drifted(self):
        for name in ('pose_protocol.py', 'session_protocol.py'):
            reference = (ROOT/'tools'/name).read_text()
            bundled = (ROOT/'server/protocol'/name).read_text()
            bundled = bundled.replace('from .pose_protocol import', 'from pose_protocol import')
            self.assertEqual(bundled, reference, name)

    def test_protocol_mirrors_reference_codec(self):
        path=ROOT/'tools/pose_protocol.py'
        spec=importlib.util.spec_from_file_location('dedicated_reference_pose',path)
        module=importlib.util.module_from_spec(spec)
        sys.modules[spec.name]=module
        spec.loader.exec_module(module)
        for kwargs in ({}, {'sampled_us':100}, {'sampled_us':100,'engine_rpm':2000.},
                       {'sampled_us':100,'engine_rpm':2000.,'wheel_phase':(0.,)*4,'wheel_speed':(0.,)*4}):
            ours=self.value(1,**kwargs)
            reference=module.Pose(**ours.__dict__)
            self.assertEqual(pose.encode(ours,self.config.room_key),module.encode(reference,self.config.room_key))

    def test_source_package_is_allowlisted_and_runs_in_isolation(self):
        output=package(self.directory/'server.zip')
        with zipfile.ZipFile(output) as archive:
            self.assertEqual(set(archive.namelist()),{'server/'+path for path in FILES})
            extract=self.directory/'extracted'
            archive.extractall(extract)
        result=subprocess.run([sys.executable,'-m','server','--config',str(self.config_path),'--check-config'],cwd=extract,env=dict(os.environ,FH6MP_ROOM_KEY=ROOM),capture_output=True,text=True)
        self.assertEqual(result.returncode,0,result.stderr)

    def test_real_udp_process_survives_leave_and_stops_cleanly(self):
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as reservation:
            reservation.bind(('127.0.0.1',0));port=reservation.getsockname()[1]
        log=self.directory/'server.log'
        with log.open('w') as stream:
            child=subprocess.Popen([sys.executable,'-m','server','--config',str(self.config_path),'--port',str(port)],cwd=ROOT,env=dict(os.environ,FH6MP_ROOM_KEY=ROOM),stdout=stream,stderr=stream)
        def stop():
            if child.poll() is None:
                child.terminate()
                child.wait(timeout=5)
        self.addCleanup(stop)
        address=('127.0.0.1',port)
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as a, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as b:
            a.bind(('127.0.0.1',0));b.bind(('127.0.0.1',0))
            a.settimeout(.2);b.settimeout(2)
            deadline=time.monotonic()+5
            while 'server_ready' not in log.read_text() and child.poll() is None and time.monotonic()<deadline:
                time.sleep(.02)
            self.assertIn('server_ready',log.read_text())
            a.sendto(pose.encode(self.value(1),self.config.room_key),address)
            b.sendto(pose.encode(self.value(2),self.config.room_key),address)
            self.assertEqual(pose.decode(b.recvfrom(2048)[0],self.config.room_key).peer,1)
            self.assertEqual(pose.decode(a.recvfrom(2048)[0],self.config.room_key).peer,2)
            a.sendto(pose.encode(self.value(1,2,kind=pose.LEAVE),self.config.room_key),address)
            self.assertEqual(pose.decode(b.recvfrom(2048)[0],self.config.room_key).kind,pose.LEAVE)
            self.assertIsNone(child.poll())
            nonce=os.urandom(16)
            b.sendto(STATUS_REQUEST+nonce,address)
            response=b.recvfrom(2048)[0]
            self.assertEqual(response[:24],STATUS_RESPONSE+nonce)
            self.assertEqual(json.loads(response[24:])['players'],1)
            child.send_signal(signal.SIGTERM)
            self.assertEqual(child.wait(timeout=5),0)
            stop_packet=aux.decode(b.recvfrom(2048)[0],self.config.room_key)
            self.assertEqual(stop_packet.kind,aux.SERVER_STOP)
        self.assertNotIn(ROOM,log.read_text())
        state=json.loads((self.config.state_directory/'world-state.json').read_text())
        self.assertEqual(state['native_delivery'],'not-supported-by-legacy-clients')


if __name__=='__main__':unittest.main()
