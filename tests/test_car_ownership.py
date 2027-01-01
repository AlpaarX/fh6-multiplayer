"""Actual authenticated selection/relay boundary, including ledger revocation."""
from dataclasses import replace
import sqlite3
import os
from pathlib import Path
import socket
import subprocess
import threading
import time
import unittest
from unittest.mock import patch
from tests import test_authenticated_server as auth_tests
from server.auth import AuthRelay, CAPABILITIES, CAPABILITIES_REPLY
from server.protocol import car_protocol as car, pose_protocol as pose, session_protocol as aux
from server.services.accounts import account_player_id
from server.config import load_config, ConfigError


class CarOwnershipTests(unittest.TestCase):
    # Reuse the real handshake/envelope harness without inheriting its tests.
    setUp = auth_tests.AuthTests.setUp
    save_players = auth_tests.AuthTests.save_players
    hello = auth_tests.AuthTests.hello
    proof = auth_tests.AuthTests.proof
    handshake = auth_tests.AuthTests.handshake
    payload = auth_tests.AuthTests.payload
    send = auth_tests.AuthTests.send
    decode_replies = auth_tests.AuthTests.decode_replies

    def enforce(self):
        self.config = replace(self.config, enforce_owned_cars=True)
        self.relay = AuthRelay(self.config)

    def grant(self, index=0, model=4222):
        self.relay.open_accounts()
        player = account_player_id(self.identities[index])
        store, namespace = self.relay.account_store, self.relay.account_namespace
        revision = store.load(namespace, player)['revision']
        reward = ('%032x' % (revision+1))
        request = ('%032x' % (revision+101))
        store.issue_reward(namespace, player, reward, model=model)
        result = store.transact(namespace, player, 'claim',
            {'request': request, 'revision': revision, 'reward': reward})
        return result['cars'][-1]['id']

    def select(self, client, model=4222, instance=None, now=.1, stream=None):
        request = car.REQUEST.pack(b'FH6CUQ01', b'n'*16, stream or client['stream'], model,
                                   bytes.fromhex(instance) if instance else bytes(16))
        replies = self.decode_replies(client, self.send(client, request, now))
        return car.REPLY.unpack(next(reply for reply in replies if reply.startswith(b'FH6CUP01')))

    def test_unowned_model_cannot_enter_relay_or_mint_an_instance(self):
        self.enforce();client = self.handshake()
        self.assertEqual(self.select(client)[-2:], (403, 1))
        self.send(client, self.payload(client), .2)
        self.assertFalse(self.relay.legacy.peers)
        self.assertEqual(self.relay.account_store.load(self.relay.account_namespace,
            account_player_id(self.identities[0]))['cars'], [])
        self.assertIn(client['sid'], self.relay.sessions)

    def test_owned_copy_requires_selection_then_matches_model_and_stream(self):
        self.enforce();instance = self.grant();client = self.handshake()
        self.send(client, self.payload(client))
        self.assertFalse(self.relay.legacy.peers)
        reply = self.select(client, now=.2)
        self.assertEqual(reply[1:4], (client['sid'], b'n'*16, client['stream']))
        self.assertEqual(reply[5:], (4222, bytes.fromhex(instance), 0, 1))
        self.send(client, self.payload(client), .3)
        self.assertIn(client['slot'], self.relay.legacy.peers)
        bad = pose.encode(pose.Pose(client['slot'], client['stream'], 2, 99,
            (1.,100.,2.),pose.IDENTITY), client['room'])
        self.send(client, bad, .4)
        self.assertFalse(self.relay.legacy.peers)
        self.assertFalse(self.relay.sessions[client['sid']].car_instance)

    def test_another_account_namespace_or_model_is_not_ownership(self):
        self.enforce();instance = self.grant(0);client = self.handshake(1)
        self.assertEqual(self.select(client, instance=instance)[-2:], (403, 1))
        owner = self.handshake(0, now=.2)
        self.assertEqual(self.select(owner, model=99, instance=instance, now=.3)[-2:], (403, 1))
        self.assertEqual(self.select(owner, instance='ff'*16, now=.4)[-2:], (403, 1))
        self.relay.account_namespace = 'f'*64
        self.assertEqual(self.select(owner, instance=instance, now=.5)[-2:], (403, 1))

    def test_revocation_withdraws_remote_and_blocks_spec_and_pose(self):
        self.enforce();instance = self.grant();first = self.handshake();second = self.handshake(1)
        self.select(first);self.send(first, self.payload(first), .2)
        self.assertTrue(self.relay.legacy.peers)
        with self.relay.account_store.connect(write=True) as db:
            db.execute('DELETE FROM economy_cars WHERE car=?', (instance,))
        packet = aux.encode(aux.Auxiliary(aux.SPEC_BEGIN, first['slot'], first['stream'], 1, bytes(24)), first['room'])
        outgoing = self.send(first, packet, .3)
        replies = self.decode_replies(second, outgoing)
        self.assertEqual(len(replies), 1)
        self.assertEqual(pose.decode(replies[0], first['room']).kind, pose.LEAVE)
        self.assertFalse(self.relay.legacy.peers)
        self.send(first, self.payload(first, sequence=2), .4)
        self.assertFalse(self.relay.legacy.peers)

    def test_reconnect_drops_authorization_and_storage_failure_fails_closed(self):
        self.enforce();self.grant();client = self.handshake();self.select(client)
        session = self.relay.sessions[client['sid']]
        with patch.object(self.relay.account_store, 'owned_car', side_effect=sqlite3.OperationalError()):
            self.send(client, self.payload(client), .2)
            self.assertFalse(self.relay.legacy.peers)
            self.assertFalse(session.car_instance)
            self.assertEqual(self.select(client, now=.3)[-2:], (503, 1))
        self.relay = AuthRelay(self.config);client = self.handshake()
        self.send(client, self.payload(client), .4)
        self.assertFalse(self.relay.legacy.peers)

    def test_old_client_refused_policy_and_legacy_configuration_unchanged(self):
        self.enforce();client = self.handshake()
        reply = self.decode_replies(client, self.send(client,
            CAPABILITIES.pack(b'FH6CAP02', b'n'*16, 1, 3, 3)))[0]
        self.assertEqual(CAPABILITIES_REPLY.unpack(reply)[-1], 1)
        self.relay = AuthRelay(replace(self.config, enforce_owned_cars=False));client = self.handshake()
        self.assertEqual(self.select(client)[-2:], (0, 0))
        self.send(client, self.payload(client), .2)
        self.assertTrue(self.relay.legacy.peers)

    def test_malformed_selection_does_not_clear_existing_grant(self):
        self.enforce();self.grant();client = self.handshake();self.select(client)
        session = self.relay.sessions[client['sid']]
        instance = session.car_instance
        valid = car.REQUEST.pack(b'FH6CUQ01', b'n'*16, client['stream'], 4222, bytes(16))
        for raw in (valid[:-1], valid+b'!', valid[:8]+bytes(16)+valid[24:]):
            self.send(client, raw, .2)
            self.assertEqual(session.car_instance, instance)
        self.send(client, self.payload(client, kind=pose.LEAVE), .3)
        self.assertEqual(self.select(client, stream=999, now=.4)[-2:], (409, 1))

    def test_actual_c_transport_and_selection_over_loopback_udp(self):
        self.enforce();self.grant()
        root=Path(__file__).resolve().parents[1]
        driver=self.directory/'car-loopback'
        subprocess.run(['clang','-std=c11','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function',
            '-fsanitize=address,undefined','-Isrc','tests/auth_transport_loopback.c','-o',str(driver)],cwd=root,check=True)
        sock=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);sock.bind(('127.0.0.1',0));sock.settimeout(.05)
        stop=threading.Event();errors=[];observed=[]
        def serve():
            try:
                while not stop.is_set():
                    try:raw,address=sock.recvfrom(2048)
                    except socket.timeout:continue
                    outgoing=self.relay.receive(raw,address,time.monotonic())
                    observed.append(tuple(p.pose.car_id for p in self.relay.legacy.peers.values()))
                    for target,data in outgoing:sock.sendto(data,target)
            except Exception as error:errors.append(error)
        thread=threading.Thread(target=serve);thread.start()
        try:
            result=subprocess.run([str(driver),str(sock.getsockname()[1]),'car-use'],
                env={**os.environ,'FH6MP_AUTH_ID':self.identities[0].hex(),'FH6MP_AUTH_KEY':self.keys[0].hex()},
                text=True,capture_output=True,timeout=8)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr)
            self.assertIn('CAR_NATIVE_OWNED_INSTANCE_LOOPBACK=PASS',result.stdout)
        finally:
            stop.set();thread.join(1);sock.close()
        self.assertFalse(errors)
        self.assertIn((4222,),observed)
        self.assertNotIn((99,),observed)
        self.assertFalse(self.relay.legacy.peers)

    def test_policy_requires_authenticated_config_and_never_falls_back_on_bad_value(self):
        text=self.config_path.read_text().replace('enforce_owned_cars = false','enforce_owned_cars = true')
        self.config_path.write_text(text)
        self.assertTrue(load_config(self.config_path).enforce_owned_cars)
        self.config_path.write_text(text.replace('enforce_owned_cars = true','enforce_owned_cars = yes'))
        with self.assertRaises(ConfigError):load_config(self.config_path)
        legacy=(auth_tests.ROOT/'server/server.example.ini').read_text()+'\n[economy]\nenforce_owned_cars=true\n'
        self.config_path.write_text(legacy)
        with patch.dict(os.environ,{'FH6MP_ROOM_KEY':'11'*16}):
            with self.assertRaisesRegex(ConfigError,'requires authenticated'):load_config(self.config_path)

    def test_selection_is_read_only_and_explicit_copy_switch_retires_previous_vehicle(self):
        self.enforce();self.grant();self.grant()
        store=self.relay.account_store;namespace=self.relay.account_namespace;player=account_player_id(self.identities[0])
        before=store.load(namespace,player);copies=before['cars']
        client=self.handshake();other=self.handshake(1)
        self.select(client,instance=copies[0]['id']);self.send(client,self.payload(client),.2)
        request=car.REQUEST.pack(b'FH6CUQ01',b'n'*16,client['stream'],4222,bytes.fromhex(copies[1]['id']))
        outgoing=self.send(client,request,.3)
        self.assertTrue(any(p.startswith(pose.MAGIC) and pose.decode(p,client['room']).kind==pose.LEAVE
            for p in self.decode_replies(other,outgoing)))
        self.assertEqual(self.relay.sessions[client['sid']].car_instance,copies[1]['id'])
        self.assertEqual(store.load(namespace,player),before)


if __name__ == '__main__':
    unittest.main()
