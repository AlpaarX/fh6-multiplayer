"""Compile the native admission codec and compare it with independent Python crypto."""
import ctypes as C
import hashlib
import hmac
import json
import os
import socket
import threading
import time
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
U8 = C.c_ubyte
PTR = C.c_void_p


class Session(C.Structure):
    _fields_ = [('session', U8 * 16), ('tx_key', U8 * 32), ('rx_key', U8 * 32),
                ('tx_sequence', C.c_uint64), ('rx_sequence', C.c_uint64)]


class Renewal(C.Structure):
    _fields_ = [('deadline', C.c_uint64), ('confirmed_counter', C.c_uint64),
                ('pending_counter', C.c_uint64), ('sent', C.c_uint64),
                ('nonce', U8 * 16), ('pending', C.c_uint)]


class AuthWireTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory(prefix='fh6-auth-codec-')
        library = Path(cls.directory.name) / 'codec.so'
        subprocess.run(['clang', '-std=c11', '-shared', '-fPIC', '-O2', '-Wall', '-Wextra',
                        '-Werror', '-Isrc', str(ROOT / 'tests/test_auth_wire.c'), '-o', str(library)],
                       cwd=ROOT, check=True)
        cls.driver = Path(cls.directory.name) / 'transport-loopback'
        subprocess.run(['clang', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-Wno-unused-function', '-Isrc', str(ROOT / 'tests/auth_transport_loopback.c'),
                        '-o', str(cls.driver)], cwd=ROOT, check=True)
        cls.lib = C.CDLL(str(library))
        for name, args in {
            'sha': [PTR, C.c_size_t, PTR],
            'hmac': [PTR, C.c_size_t, PTR, C.c_size_t, PTR],
            'hex': [PTR, PTR, C.c_uint],
            'hello': [PTR, PTR, PTR, PTR],
            'proof': [PTR, PTR, PTR, C.c_uint, PTR],
            'accept': [C.POINTER(Session), PTR, PTR, PTR, PTR, PTR, PTR, C.c_uint, PTR],
            'wrap': [C.POINTER(Session), PTR, C.c_uint, PTR],
            'unwrap': [C.POINTER(Session), PTR, C.c_uint, PTR],
            'renew_init': [C.POINTER(Renewal), C.c_uint64],
            'renew_due': [C.POINTER(Renewal), C.c_uint64],
            'renew_begin': [C.POINTER(Renewal), C.c_uint64, PTR],
            'renew_request': [C.POINTER(Renewal), C.c_uint64, PTR],
            'renew_receive': [C.POINTER(Renewal), C.c_uint64, PTR, C.c_uint],
            'cap_request': [PTR, PTR],
            'cap_receive': [PTR, PTR, C.c_uint],
        }.items():
            function = getattr(cls.lib, 'fixture_' + name)
            function.argtypes = args
            function.restype = C.c_uint

    @classmethod
    def tearDownClass(cls):
        cls.directory.cleanup()

    def setUp(self):
        self.key = bytes(range(32))
        self.identity = bytes(range(16))
        self.client_nonce = bytes(range(16, 32))
        self.server_nonce = bytes(range(32, 48))
        self.cookie = bytes(range(32, 64))
        self.digest = hashlib.sha256(b'supported-build').digest()
        self.hello = b'FH6HEL02' + self.identity + self.client_nonce + struct.pack('<I', 2) + self.digest
        self.challenge = b'FH6CHL02' + self.client_nonce + self.server_nonce + self.cookie
        proof_tag = hmac.digest(self.key, b'FH6MP-client-v2' + self.hello + self.server_nonce + self.cookie, 'sha256')
        self.proof = b'FH6PRF02' + self.hello[8:] + self.server_nonce + self.cookie + proof_tag
        self.session_id = bytes(range(48, 64))
        self.room = bytes(range(64, 80))
        prefix = b'FH6ACC02' + self.client_nonce + self.server_nonce + self.session_id + struct.pack('<IQ', 2, 123) + self.room
        self.accept = prefix + hmac.digest(self.key, b'FH6MP-server-v2' + prefix, 'sha256')

    def admitted(self):
        session = Session()
        slot, epoch, room = C.c_uint32(), C.c_uint64(), (U8 * 16)()
        self.assertTrue(self.lib.fixture_accept(C.byref(session), C.byref(slot), C.byref(epoch), room,
                                               self.hello, self.proof, self.accept, len(self.accept), self.key))
        self.assertEqual((slot.value, epoch.value, bytes(room)), (2, 123, self.room))
        return session

    def test_sha256_known_answers_and_padding_boundaries(self):
        for data in [b'', b'abc', b'a' * 55, b'a' * 56, b'a' * 64, b'a' * 65, b'a' * 1000000]:
            output = (U8 * 32)()
            self.lib.fixture_sha(data, len(data), output)
            self.assertEqual(bytes(output), hashlib.sha256(data).digest())

    def test_hmac_rfc4231_known_answers(self):
        cases = [
            (b'\x0b' * 20, b'Hi There', 'b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7'),
            (b'Jefe', b'what do ya want for nothing?', '5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843'),
            (b'\xaa' * 20, b'\xdd' * 50, '773ea91e36800e46854db8ebd09181a72959098b3ef8c122d9635514ced565fe'),
            (bytes(range(1, 26)), b'\xcd' * 50, '82558a389a443c0ea4cc819899f2083a85f0faa3e578f8077a2e3ff46729665b'),
            (b'\x0c' * 20, b'Test With Truncation', 'a3b6167473100ee06e0c796c2955552b'),
            (b'\xaa' * 131, b'This is a test using a larger than block-size key and a larger than block-size data. The key needs to be hashed before being used by the HMAC algorithm.', '9b09ffa71b942fcb27635fbcd5b0e944bfdc63644f0713938a7f51535c3a35e2'),
            (b'\xaa' * 131, b'Test Using Larger Than Block-Size Key - Hash Key First', '60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54'),
        ]
        for key, data, expected in cases:
            output = (U8 * 32)()
            self.lib.fixture_hmac(key, len(key), data, len(data), output)
            self.assertEqual(bytes(output).hex()[:len(expected)], expected)

    def test_hello_proof_and_direction_keys_match_python(self):
        hello, proof = (U8 * 76)(), (U8 * 156)()
        self.lib.fixture_hello(hello, self.identity, self.client_nonce, self.digest)
        self.assertEqual(bytes(hello), self.hello)
        self.assertTrue(self.lib.fixture_proof(proof, hello, self.challenge, 72, self.key))
        self.assertEqual(bytes(proof), self.proof)
        session = self.admitted()
        suffix = self.client_nonce + self.server_nonce + self.session_id
        self.assertEqual(bytes(session.tx_key), hmac.digest(self.key, b'FH6MP-c2s-v2' + suffix, 'sha256'))
        self.assertEqual(bytes(session.rx_key), hmac.digest(self.key, b'FH6MP-s2c-v2' + suffix, 'sha256'))
        self.assertEqual(bytes(session.session), self.session_id)

    def test_challenge_nonce_size_and_magic_are_required(self):
        output = (U8 * 156)()
        for challenge in [self.challenge[:-1], self.challenge + b'!', b'X' + self.challenge[1:], self.challenge[:8] + b'\0' * 16 + self.challenge[24:], self.challenge[:24] + b'\0' * 16 + self.challenge[40:]]:
            self.assertFalse(self.lib.fixture_proof(output, self.hello, challenge, len(challenge), self.key))

    def test_accept_never_mutates_state_on_rejection(self):
        session = self.admitted()
        previous = bytes(session)
        for accept in [self.accept[:-1], self.accept + b'!', b'X' + self.accept[1:]] + [self.accept[:i] + bytes([self.accept[i] ^ 1]) + self.accept[i+1:] for i in (8, 24, 40, 56, 60, 68, 84, 115)]:
            slot, epoch, room = C.c_uint32(9), C.c_uint64(9), (U8 * 16)(*([9] * 16))
            self.assertFalse(self.lib.fixture_accept(C.byref(session), C.byref(slot), C.byref(epoch), room,
                                                    self.hello, self.proof, accept, len(accept), self.key))
            self.assertEqual(bytes(session), previous)
            self.assertEqual((slot.value, epoch.value, bytes(room)), (9, 9, bytes([9] * 16)))
        for offset, value in [(40, b'\0' * 16), (56, struct.pack('<I', 0)), (56, struct.pack('<I', 3)), (60, b'\0' * 8)]:
            prefix = self.accept[:offset] + value + self.accept[offset + len(value):84]
            accept = prefix + hmac.digest(self.key, b'FH6MP-server-v2' + prefix, 'sha256')
            self.assertFalse(self.lib.fixture_accept(C.byref(session), C.byref(C.c_uint32()), C.byref(C.c_uint64()), (U8 * 16)(), self.hello, self.proof, accept, len(accept), self.key))

    def test_secure_payload_python_interoperability_and_replay(self):
        session = self.admitted()
        payload = b'FH6BYE02'
        packet = (U8 * 1144)()
        size = self.lib.fixture_wrap(C.byref(session), payload, len(payload), packet)
        expected = b'FH6SEC02' + self.session_id + struct.pack('<QI', 1, len(payload)) + payload
        self.assertEqual(bytes(packet[:size]), expected + hmac.digest(bytes(session.tx_key), expected, 'sha256'))
        inner = b'FH6CTL02' + bytes(92)
        prefix = b'FH6SEC02' + self.session_id + struct.pack('<QI', 1, len(inner)) + inner
        incoming = prefix + hmac.digest(bytes(session.rx_key), prefix, 'sha256')
        output = (U8 * 1076)()
        self.assertEqual(self.lib.fixture_unwrap(C.byref(session), incoming, len(incoming), output), len(inner))
        self.assertEqual(bytes(output[:len(inner)]), inner)
        self.assertFalse(self.lib.fixture_unwrap(C.byref(session), incoming, len(incoming), output))
        self.assertEqual(session.rx_sequence, 1)

    def test_invalid_envelope_cannot_advance_receive_sequence(self):
        session = self.admitted()
        prefix = b'FH6SEC02' + self.session_id + struct.pack('<QI', 100, 1) + b'x'
        incoming = prefix + hmac.digest(bytes(session.rx_key), prefix, 'sha256')
        output = (U8 * 1076)()
        bad_packets = [incoming[:-1], incoming + b'!']
        bad_packets += [incoming[:i] + bytes([incoming[i] ^ 1]) + incoming[i+1:] for i in (0, 8, 24, 32, 36, len(incoming)-1)]
        bad_packets += [prefix + hmac.digest(bytes(session.tx_key), prefix, 'sha256')]
        for packet in bad_packets:
            self.assertFalse(self.lib.fixture_unwrap(C.byref(session), packet, len(packet), output))
            self.assertEqual(session.rx_sequence, 0)
        self.assertEqual(self.lib.fixture_unwrap(C.byref(session), incoming, len(incoming), output), 1)

    def test_maximum_payload_zero_length_and_sequence_exhaustion(self):
        session = self.admitted()
        packet = (U8 * 1144)()
        self.assertEqual(self.lib.fixture_wrap(C.byref(session), b'x' * 1076, 1076, packet), 1144)
        self.assertFalse(self.lib.fixture_wrap(C.byref(session), b'', 0, packet))
        self.assertFalse(self.lib.fixture_wrap(C.byref(session), b'x' * 1077, 1077, packet))
        session.tx_sequence = (1 << 64) - 1
        self.assertFalse(self.lib.fixture_wrap(C.byref(session), b'x', 1, packet))

    def test_renewal_threshold_retry_and_python_wire(self):
        renewal = Renewal()
        self.assertTrue(self.lib.fixture_renew_init(C.byref(renewal), 5000))
        self.assertEqual(renewal.deadline, 605000)
        self.assertFalse(self.lib.fixture_renew_due(C.byref(renewal), 544999))
        self.assertTrue(self.lib.fixture_renew_due(C.byref(renewal), 545000))
        before = bytes(renewal)
        self.assertFalse(self.lib.fixture_renew_begin(C.byref(renewal), 545000, bytes(16)))
        self.assertEqual(bytes(renewal), before)
        self.assertTrue(self.lib.fixture_renew_begin(C.byref(renewal), 545000, self.client_nonce))
        packet = (U8 * 32)()
        self.assertEqual(self.lib.fixture_renew_request(C.byref(renewal), 545000, packet), 32)
        self.assertEqual(bytes(packet), b'FH6REN02' + self.client_nonce + struct.pack('<Q', 1))
        self.assertFalse(self.lib.fixture_renew_request(C.byref(renewal), 545249, packet))
        self.assertEqual(self.lib.fixture_renew_request(C.byref(renewal), 545250, packet), 32)
        self.assertEqual(bytes(packet), b'FH6REN02' + self.client_nonce + struct.pack('<Q', 1))
        reply = b'FH6RNO02' + self.client_nonce + struct.pack('<QI', 1, 599750)
        self.assertTrue(self.lib.fixture_renew_receive(C.byref(renewal), 545250, reply, len(reply)))
        self.assertEqual((renewal.deadline, renewal.confirmed_counter, renewal.pending), (1145000, 1, 0))
        snapshot = bytes(renewal)
        self.assertFalse(self.lib.fixture_renew_receive(C.byref(renewal), 545500, reply, len(reply)))
        self.assertEqual(bytes(renewal), snapshot, 'duplicate acceptance must not extend deadline')
        self.assertTrue(self.lib.fixture_renew_begin(C.byref(renewal), 1085000, self.server_nonce))
        self.assertEqual(renewal.pending_counter, 2)

    def test_renewal_invalid_unsolicited_expired_and_counter_exhaustion(self):
        renewal = Renewal()
        self.lib.fixture_renew_init(C.byref(renewal), 5000)
        reply = b'FH6RNO02' + self.client_nonce + struct.pack('<QI', 1, 600000)
        self.assertFalse(self.lib.fixture_renew_receive(C.byref(renewal), 545000, reply, len(reply)))
        self.assertTrue(self.lib.fixture_renew_begin(C.byref(renewal), 545000, self.client_nonce))
        bad = [reply[:-1], reply+b'!', b'X'+reply[1:]]
        bad += [b'FH6RNO02'+nonce+struct.pack('<QI', counter, remaining)
                for nonce, counter, remaining in [(bytes(16),1,600000), (self.server_nonce,1,600000),
                    (self.client_nonce,0,600000), (self.client_nonce,2,600000),
                    (self.client_nonce,1,0), (self.client_nonce,1,600001)]]
        snapshot = bytes(renewal)
        for packet in bad:
            self.assertFalse(self.lib.fixture_renew_receive(C.byref(renewal), 545500, packet, len(packet)))
            self.assertEqual(bytes(renewal), snapshot)
        self.assertFalse(self.lib.fixture_renew_receive(C.byref(renewal), 605000, reply, len(reply)))
        self.assertFalse(self.lib.fixture_renew_request(C.byref(renewal), 605000, (U8*32)()))
        self.lib.fixture_renew_init(C.byref(renewal), 5000)
        renewal.confirmed_counter = (1 << 64)-1
        self.assertFalse(self.lib.fixture_renew_begin(C.byref(renewal), 545000, self.client_nonce))
        self.assertFalse(self.lib.fixture_renew_init(C.byref(renewal), (1 << 64)-1))

    @patch.dict(os.environ, {"FH6MP_TEST_CODEC_KEY": bytes(range(32)).hex()})
    def _native_transport_udp(self, mode):
        from server.auth import AuthRelay
        from server.config import Config
        with tempfile.TemporaryDirectory(prefix='fh6-auth-live-') as directory:
            base = Path(directory)
            players = base / 'players.json'
            players.write_text(json.dumps({'schema': 1, 'players': [{'identity': self.identity.hex(),
                                'key_env': 'FH6MP_TEST_CODEC_KEY', 'enabled': True}]}))
            config = Config(path=base/'server.ini', name='Codec loopback', bind='127.0.0.1',
                            public_address='', port=20067, capacity=2, timeout_seconds=3,
                            room_key=bytes(range(16)), disable_ai=False, spawn=None,
                            state_directory=base/'data', log_level='info', status_enabled=True,
                            schema=2, mode='authenticated', players_file=players)
            relay = AuthRelay(config)
            if mode == 'unsupported' or mode.startswith('cap-refuse-'):
                current_inner = relay.inner
                def unsupported_inner(session, payload, now):
                    if mode == 'unsupported' and payload.startswith(b'FH6REN02'):
                        return False, []
                    if payload.startswith(b'FH6CAP02'):
                        if mode == 'cap-refuse-old':
                            return False, []
                        if mode == 'cap-refuse-incompatible':
                            reply=b'FH6CPO02'+payload[8:24]+struct.pack('<IIII',1,1,1,1)
                            return True,[relay.wrap(session,reply)]
                        if mode == 'cap-refuse-wrong-nonce':
                            reply=b'FH6CPO02'+b'x'*16+struct.pack('<IIII',1,3,3,0)
                            return True,[relay.wrap(session,reply)]
                    return current_inner(session, payload, now)
                relay.inner = unsupported_inner
            done = threading.Event()
            errors = []
            logical_offset = [0.0]
            relay_lock = threading.Lock()
            renew_counts = {}
            renew_deadlines = {}
            original_created = []
            capability_replies = [0]
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
                sock.bind(('127.0.0.1', 0))
                sock.settimeout(.02)
                def serve():
                    try:
                        while not done.is_set():
                            try:
                                data, address = sock.recvfrom(2048)
                                with relay_lock:
                                    outgoing = relay.receive(data, address, time.monotonic()+logical_offset[0])
                            except socket.timeout:
                                with relay_lock:
                                    outgoing = relay.expire(time.monotonic()+logical_offset[0])
                            for address, packet in outgoing:
                                if packet[:8] == b'FH6SEC02' and packet[36:44] == b'FH6CPO02':
                                    capability_replies[0] += 1
                                    if mode == 'cap-drop' and capability_replies[0] <= 2:
                                        continue
                                    sock.sendto(packet, address)
                                    if mode == 'cap-drop':
                                        sock.sendto(packet, address)  # Same outer sequence is a replay.
                                elif packet[:8] == b'FH6SEC02' and packet[36:44] == b'FH6RNO02':
                                    counter = struct.unpack_from('<Q', packet, 60)[0]
                                    with relay_lock:
                                        current = relay.sessions[packet[8:24]]
                                        deadline = current.auth_deadline
                                        if counter in renew_deadlines:
                                            if deadline != renew_deadlines[counter]:
                                                raise AssertionError('retry changed server authorization deadline')
                                        else:
                                            renew_deadlines[counter] = deadline
                                        renew_counts[counter] = renew_counts.get(counter, 0)+1
                                        duplicate = relay.wrap(current, packet[36:-32])[1]
                                    if renew_counts[counter] == 1:
                                        continue  # Lost first acceptance must cause a fresh-envelope retry.
                                    sock.sendto(packet, address)
                                    sock.sendto(duplicate, address)  # Authenticated duplicate must not extend client lease.
                                else:
                                    sock.sendto(packet, address)
                    except Exception as error:
                        errors.append(error)
                thread = threading.Thread(target=serve, daemon=True)
                thread.start()
                try:
                    process = subprocess.Popen([str(self.driver), str(sock.getsockname()[1]), mode],
                                               env={**os.environ, 'FH6MP_AUTH_ID': self.identity.hex(),
                                                    'FH6MP_AUTH_KEY': self.key.hex()},
                                               stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                               stderr=subprocess.PIPE, text=True)
                    output = []
                    try:
                        for line in process.stdout:
                            output.append(line)
                            if line.startswith('AUTH_TEST_ADVANCE='):
                                delta = int(line.strip().split('=')[1])/1000
                                with relay_lock:
                                    logical_offset[0] += delta
                                    for current in relay.sessions.values():
                                        if not original_created:
                                            original_created.append(current.created)
                                        self.assertEqual(current.created, original_created[0])
                                        # Skipped time models ordinary heartbeat traffic continuing;
                                        # authorization/admission timestamps are deliberately not shifted.
                                        current.seen += delta
                                    for peer in relay.legacy.peers.values():
                                        peer.seen += delta
                                process.stdin.write('continue\n')
                                process.stdin.flush()
                        _, stderr = process.communicate(timeout=6)
                    finally:
                        if process.poll() is None:
                            process.kill()  # Test executable has no game/native resources.
                            process.communicate()
                    transcript = ''.join(output)
                    self.assertEqual(process.returncode, 0, transcript + stderr)
                    if mode == 'renewal':
                        self.assertIn('AUTH_NATIVE_TRANSPORT_LOOPBACK=PASS', transcript)
                        self.assertIn('AUTH_NATIVE_RENEWAL_LOOPBACK=PASS', transcript)
                        self.assertEqual(set(renew_counts), {1, 2})
                        self.assertTrue(all(count >= 2 for count in renew_counts.values()))
                        self.assertGreaterEqual(logical_offset[0], 1200)
                    elif mode == 'unsupported':
                        self.assertIn('AUTH_NATIVE_UNSUPPORTED_RENEWAL=PASS', transcript)
                        self.assertFalse(renew_counts)
                    elif mode.startswith('cap-refuse-'):
                        self.assertIn('AUTH_NATIVE_CAPABILITIES_REFUSED=PASS', transcript)
                        self.assertNotIn('NETWORK_CAPABILITIES version=1', transcript)
                        self.assertFalse(relay.legacy.peers, 'no pose/native readiness after refused capabilities')
                    else:
                        self.assertIn('AUTH_NATIVE_TRANSPORT_LOOPBACK=PASS', transcript)
                        self.assertIn('NETWORK_CAPABILITIES version=1', transcript)
                        self.assertGreaterEqual(capability_replies[0], 3)
                    deadline = time.monotonic() + .5
                    while relay.sessions and time.monotonic() < deadline:
                        time.sleep(.01)
                    self.assertFalse(relay.sessions, 'authenticated explicit close must release server slot')
                finally:
                    done.set()
                    thread.join(timeout=1)
                self.assertFalse(errors)

    def test_actual_native_transport_against_python_udp_server(self):
        self._native_transport_udp('renewal')

    def test_server_stopping_renewal_after_negotiation_expires_cooperatively(self):
        self._native_transport_udp('unsupported')

    def test_capabilities_drop_duplicate_replies_before_native_readiness(self):
        self._native_transport_udp('cap-drop')

    def test_capabilities_missing_required_feature_refuses_before_pose(self):
        self._native_transport_udp('cap-refuse-incompatible')

    def test_old_server_without_capability_reply_refuses_before_pose(self):
        self._native_transport_udp('cap-refuse-old')

    def test_capabilities_signed_wrong_nonce_never_accepts(self):
        self._native_transport_udp('cap-refuse-wrong-nonce')

    def test_capability_cancel_releases_proved_slot_without_pose(self):
        self._native_transport_udp('cap-refuse-cancel')

    def test_credential_hex_strict_lengths_and_characters(self):
        output = (U8 * 32)()
        self.assertTrue(self.lib.fixture_hex(self.key.hex().encode(), output, 32))
        self.assertEqual(bytes(output), self.key)
        for text in [b'0' * 63, b'0' * 65, b'g' * 64, b' ' * 64]:
            self.assertFalse(self.lib.fixture_hex(text, output, 32))

    def test_capability_codec_exact_nonce_version_selection_and_status(self):
        request = (U8 * 36)()
        self.lib.fixture_cap_request(request, self.client_nonce)
        self.assertEqual(bytes(request), b'FH6CAP02'+self.client_nonce+struct.pack('<III', 1, 31, 3))
        reply = b'FH6CPO02'+self.client_nonce+struct.pack('<IIII', 1, 3, 3, 0)
        self.assertEqual(self.lib.fixture_cap_receive(self.client_nonce, reply, len(reply)), 1)
        for candidate in (reply[:-1], reply+b'!', b'X'+reply[1:],
                          reply[:8]+self.server_nonce+reply[24:]):
            self.assertEqual(self.lib.fixture_cap_receive(self.client_nonce, candidate, len(candidate)), 0)
        for fields in ((2,3,3,0), (1,1,1,0), (1,3,1,0), (1,3,7,0), (1,3,3,1), (1,3,3,2), (1,31,15,0), (1,31,95,0)):
            candidate=b'FH6CPO02'+self.client_nonce+struct.pack('<IIII',*fields)
            # ctypes intentionally exposes the signed result through uint.
            self.assertEqual(self.lib.fixture_cap_receive(self.client_nonce,candidate,len(candidate)), 0xffffffff)
        # Purchase is optional for an older server, selected when implemented,
        # and an unknown advertised bit is ignored unless required locally.
        for supported, selected in ((15,15), (31,31), (31|64,31)):
            candidate=b'FH6CPO02'+self.client_nonce+struct.pack('<IIII',1,supported,selected,0)
            self.assertEqual(self.lib.fixture_cap_receive(self.client_nonce,candidate,len(candidate)),1)


if __name__ == '__main__':
    unittest.main()
