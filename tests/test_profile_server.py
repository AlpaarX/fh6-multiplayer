import concurrent.futures
import hashlib
import http.client
import struct
import sys
import tempfile
import threading
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from profile_server import EMPTY, ProfileStore, ThreadingHTTPServer, handler, validate_snapshot


def snapshot(files):
    out = b'FH6SAVE1' + struct.pack('<I', len(files))
    for name, data in files:
        name = name.encode('ascii')
        out += struct.pack('<HI', len(name), len(data)) + name + data
    return out


class ProfileServerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / 'profiles.sqlite3'
        self.store = ProfileStore(self.path)

    def test_fresh_profiles_are_separate_by_room_and_persistent_identity(self):
        data = snapshot([('User/C_ProfileData', b'credits=1 xp=2 garage=3')])
        self.assertEqual(self.store.load('room-a', 'player-a'), (0, EMPTY))
        self.assertEqual(self.store.save('room-a', 'player-a', 0, data), 1)
        self.assertEqual(ProfileStore(self.path).load('room-a', 'player-a'), (1, data))
        self.assertEqual(self.store.load('room-a', 'player-b'), (0, EMPTY))
        self.assertEqual(self.store.load('room-b', 'player-a'), (0, EMPTY))

    def test_concurrent_stale_sessions_cannot_overwrite_progress(self):
        self.store.load('room', 'player')
        first = snapshot([('User/profile', b'first')])
        second = snapshot([('User/profile', b'second')])
        with concurrent.futures.ThreadPoolExecutor() as pool:
            results = list(pool.map(lambda data: self.store.save('room', 'player', 0, data), (first, second)))
        self.assertEqual(results.count(1), 1)
        self.assertEqual(results.count(None), 1)
        revision, saved = self.store.load('room', 'player')
        self.assertEqual(revision, 1)
        self.assertIn(saved, (first, second))

    def test_bad_snapshots_do_not_change_database(self):
        self.store.load('room', 'player')
        for bad in [b'', EMPTY + b'junk', b'FH6SAVE1' + struct.pack('<I', 5000),
                    snapshot([('../x', b'')]), snapshot([('C:/x', b'')]),
                    snapshot([('x\\y', b'')]), snapshot([('x:ads', b'')]),
                    snapshot([('NUL.txt', b'')]), snapshot([('a/COM1', b'')]),
                    snapshot([('x.', b'')]), snapshot([('x ', b'')]),
                    snapshot([('X', b''), ('x', b'')]),
                    snapshot([('x', b''), ('x/file', b'')]),
                    snapshot([('a\0b', b'')])]:
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                self.store.save('room', 'player', 0, bad)
        self.assertEqual(self.store.load('room', 'player'), (0, EMPTY))

    def test_http_auth_download_commit_conflict_and_restart(self):
        room = '1' * 32
        token = '2' * 64
        server = ThreadingHTTPServer(('127.0.0.1', 0), handler(self.store, room))
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)

        def request(method, data=None, headers=None):
            connection = http.client.HTTPConnection('127.0.0.1', server.server_port, timeout=3)
            connection.request(method, '/v1/profile', body=data, headers=headers or {})
            response = connection.getresponse()
            result = response.status, response.getheader('ETag'), response.read()
            connection.close()
            return result

        headers = {'Authorization': 'Bearer ' + token, 'X-Room-Key': room}
        self.assertEqual(request('GET')[0], 403)
        self.assertEqual(request('GET', headers=headers), (200, '0', EMPTY))
        saved = snapshot([('User/profile', b'new progress')])
        self.assertEqual(request('PUT', saved, {**headers, 'If-Match': '0'}), (200, '1', b''))
        self.assertEqual(request('PUT', EMPTY, {**headers, 'If-Match': '0'})[0], 409)
        self.assertEqual(request('GET', headers=headers), (200, '1', saved))
        self.assertEqual(request('PUT', b'not a snapshot', {**headers, 'If-Match': '1'})[0], 400)
        player = hashlib.sha256(bytes.fromhex(token)).hexdigest()
        room_id = hashlib.sha256(bytes.fromhex(room)).hexdigest()
        self.assertEqual(ProfileStore(self.path).load(room_id, player), (1, saved))


if __name__ == '__main__':
    unittest.main()
