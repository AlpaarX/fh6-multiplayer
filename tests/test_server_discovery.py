"""Compile and exercise the launcher's real bounded discovery/bookmark helpers."""
import ctypes
import json
from pathlib import Path
import random
import shutil
import socket
import threading
import time
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
NONCE = bytes(range(16))


class PublicStatus(ctypes.Structure):
    _fields_ = [(key, ctypes.c_uint) for key in ('schema', 'protocol', 'players', 'capacity')] + [
        ('name', ctypes.c_char * 97), ('access', ctypes.c_char * 33), ('mode', ctypes.c_char * 33)]


class ServerDiscoveryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which('clang') or shutil.which('cc')
        if not compiler:
            raise unittest.SkipTest('C compiler required for launcher codec checks')
        cls.temp = tempfile.TemporaryDirectory(prefix='fh6-status-tests-')
        path = Path(cls.temp.name)
        source = path / 'fixture.c'
        source.write_text('''
#include "launcher/server_status.h"
#include "launcher/server_bookmarks.h"
int read_status(const void *data,size_t size,const unsigned char *nonce,ServerStatus *out)
{ return server_status_read(data,size,nonce,out); }
int bookmark_checks(void)
{
    LauncherEndpoints favorites={0},recent={0};
    LauncherEndpoint e={L"127.0.0.1",20067},other={L"127.0.0.2",20068};
    if(!launcher_endpoints_add(&favorites,&e,0) || !launcher_endpoints_add(&favorites,&e,0) || favorites.count!=1)return 1;
    if(!launcher_endpoints_add(&recent,&e,1) || !launcher_endpoints_add(&recent,&other,1) || recent.count!=2)return 2;
    if(!launcher_endpoint_equal(&recent.items[0],&other))return 3;
    if(!launcher_endpoints_add(&recent,&e,1) || recent.count!=2 || !launcher_endpoint_equal(&recent.items[0],&e))return 4;
    for(unsigned i=0;i<20;i++) { e.port=(unsigned short)(20000+i);launcher_endpoints_add(&recent,&e,1); }
    if(recent.count!=8 || recent.items[0].port!=20019 || recent.items[7].port!=20012)return 5;
    for(unsigned i=0;i<7;i++) { e.port=(unsigned short)(21000+i);if(!launcher_endpoints_add(&favorites,&e,0))return 6; }
    e.port=22000;if(launcher_endpoints_add(&favorites,&e,0) || favorites.count!=8)return 7;
    e.port=21003;launcher_endpoints_remove(&favorites,&e);
    if(favorites.count!=7 || launcher_endpoints_find(&favorites,&e)>=0)return 8;
    e.address[0]='\\n';if(launcher_endpoints_add(&favorites,&e,0))return 9;
    e.address[0]='1';e.port=0;if(launcher_endpoints_add(&favorites,&e,0))return 10;
    return 0;
}
''')
        library = path / 'fixture.so'
        subprocess.run([compiler, '-std=c11', '-shared', '-fPIC', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-I'+str(ROOT/'src'), str(source), '-o', str(library)], check=True, capture_output=True)
        cls.library = ctypes.CDLL(str(library))
        cls.library.read_status.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.POINTER(PublicStatus)]
        cls.library.read_status.restype = ctypes.c_int
        cls.library.bookmark_checks.restype = ctypes.c_int

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def document(self, **updates):
        value = dict(schema=1, name='Private server', players=1, capacity=2,
                     protocol=1, access='private-room-key', mode='dedicated-legacy')
        value.update(updates)
        return value

    def packet(self, document=None, *, nonce=NONCE, ensure_ascii=False):
        return b'FH6INFO1' + nonce + json.dumps(document or self.document(), ensure_ascii=ensure_ascii, separators=(',', ':')).encode()

    def decode(self, packet):
        result = PublicStatus()
        ok = self.library.read_status(packet, len(packet), NONCE, ctypes.byref(result))
        return ok, result

    def test_real_public_schema_and_unicode_names(self):
        for escaped in (False, True):
            name = '東京 🏎 server'
            ok, result = self.decode(self.packet(self.document(name=name), ensure_ascii=escaped))
            self.assertEqual(ok, 1)
            self.assertEqual(result.name.decode(), name)
            self.assertEqual((result.players, result.capacity, result.protocol), (1, 2, 1))

    def test_source_query_correlation_and_datagram_bounds(self):
        packet = self.packet()
        for invalid in (packet[:20], b'badmagic'+packet[8:], self.packet(nonce=b'x'*16),
                        packet+b' '*1024, packet+b'\0', packet+b'{}', packet[:-1]):
            self.assertEqual(self.decode(invalid)[0], 0)

    def test_duplicate_unknown_and_missing_fields(self):
        document = self.document()
        for key in document:
            missing = dict(document)
            del missing[key]
            self.assertEqual(self.decode(self.packet(missing))[0], 0, key)
        self.assertEqual(self.decode(self.packet(self.document(secret='must not be advertised')))[0], 0)
        duplicate = self.packet()[:-1]+b',"name":"duplicate"}'
        self.assertEqual(self.decode(duplicate)[0], 0)

    def test_numeric_and_label_validation(self):
        for changes in ({'schema': 2}, {'protocol': 0}, {'players': 3}, {'players': -1},
                        {'players': 1.0}, {'capacity': 0}, {'capacity': 65536}, {'name': ''},
                        {'name': 'x'*97}, {'access': 'x'*33}, {'mode': '東京'},
                        {'name': 'control\ntext'}, {'name': '\x00'}, {'name': '\u202etext'}):
            self.assertEqual(self.decode(self.packet(self.document(**changes)))[0], 0, changes)
        self.assertEqual(self.decode(self.packet().replace(b'"players":1', b'"players":01'))[0], 0)
        self.assertEqual(self.decode(self.packet(self.document(protocol=2)))[0], 1)  # UI reports incompatible protocol.

    def test_utf8_and_surrogates_are_validated(self):
        packet = self.packet()
        for bad in (b'\xc0\xaf', b'\xed\xa0\x80', b'\xf4\x90\x80\x80', b'\x80', b'\\ud800',
                    b'\\udc00', b'\\ud800\\u1234', b'\\u0000', b'\\u0085'):
            self.assertEqual(self.decode(packet.replace(b'Private server', bad))[0], 0, bad)

    def test_deterministic_malformed_input_never_yields_partial_state(self):
        randomizer = random.Random(7701)
        valid = self.packet()
        for _ in range(1000):
            packet = bytearray(valid)
            for _ in range(randomizer.randrange(1, 5)):
                packet[randomizer.randrange(len(packet))] = randomizer.randrange(256)
            ok, result = self.decode(bytes(packet))
            if ok:
                self.assertEqual(result.schema, 1)
                self.assertGreaterEqual(result.capacity, result.players)
                result.name.decode('utf-8')
            else:
                self.assertEqual(result.schema, 0)
                self.assertEqual(result.name, b'')

    def test_bookmark_order_limits_deduplication_and_removal(self):
        self.assertEqual(self.library.bookmark_checks(), 0)

    def test_standalone_server_udp_response_decodes_in_native_launcher_codec(self):
        from dataclasses import replace
        from server.config import load_config
        from server.runtime import run
        with tempfile.TemporaryDirectory(prefix='fh6-discovery-udp-') as temp:
            config_file = Path(temp)/'server.ini'
            config_file.write_text((ROOT/'server/server.example.ini').read_text())
            config = load_config(config_file, environ={'FH6MP_ROOM_KEY': '12'*16})
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reserve:
                reserve.bind(('127.0.0.1', 0))
                number = reserve.getsockname()[1]
            config = replace(config, port=number, name='Native discovery 東京')
            stop = threading.Event()
            failures = []
            def serve():
                try:
                    run(config, stop)
                except Exception as error:
                    failures.append(error)
            worker = threading.Thread(target=serve)
            worker.start()
            try:
                with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as query:
                    query.connect(('127.0.0.1', number))
                    query.settimeout(.1)
                    deadline = time.monotonic()+3
                    response = None
                    while time.monotonic()<deadline and not failures:
                        try:
                            query.send(b'FH6STAT1'+NONCE)
                            response = query.recv(1025)
                            break
                        except (TimeoutError, ConnectionRefusedError):
                            time.sleep(.03)
                    self.assertEqual(failures, [])
                    self.assertIsNotNone(response)
                    ok, result = self.decode(response)
                    self.assertEqual(ok, 1)
                    self.assertEqual(result.name.decode(), 'Native discovery 東京')
                    self.assertEqual((result.players, result.capacity), (0, 2))
                    self.assertNotIn(b'12121212121212121212121212121212', response)
            finally:
                stop.set()
                worker.join(3)
                self.assertFalse(worker.is_alive())



if __name__ == '__main__':
    unittest.main()
