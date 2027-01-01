import functools
import hashlib
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from serve_game_copy import Handler, inventory


class CopyTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = Path(self.directory.name)
        (self.root/'example.bin').write_bytes(b'0123456789')
        (self.root/'empty.bin').write_bytes(b'')
        (self.root/'vkd3d-proton.cache').write_bytes(b'ignored')
        self.manifest = inventory(self.root)
        handler = functools.partial(Handler, root=self.root, manifest=self.manifest,
                                    prefix='/secret', bundle=b'zip')
        self.server = ThreadingHTTPServer(('127.0.0.1', 0), handler)
        self.thread = threading.Thread(target=self.server.serve_forever)
        self.thread.start()
        self.url = 'http://127.0.0.1:'+str(self.server.server_port)
        self.index = next(f['index'] for f in self.manifest['files'] if f['path']=='example.bin')

    def tearDown(self):
        self.server.shutdown();self.thread.join();self.server.server_close();self.directory.cleanup()

    def request(self, path, **headers):
        return urllib.request.urlopen(urllib.request.Request(self.url+path, headers=headers), timeout=2)

    def test_manifest_and_complete_file(self):
        with self.request('/secret/manifest.json') as r:
            self.assertEqual(json.load(r)['bytes'], 10)
        with self.request('/secret/file/'+str(self.index)) as r:
            self.assertEqual(r.read(), b'0123456789')
        with self.request('/secret/sha256/'+str(self.index)) as r:
            self.assertEqual(json.load(r)['sha256'], hashlib.sha256(b'0123456789').hexdigest())

    def test_resume_range_and_invalid_ranges(self):
        path = '/secret/file/'+str(self.index)
        with self.request(path, Range='bytes=4-') as r:
            self.assertEqual(r.status, 206)
            self.assertEqual(r.headers['Content-Range'], 'bytes 4-9/10')
            self.assertEqual(r.read(), b'456789')
        for value in ('bytes=20-', 'bytes=8-2', 'bytes=-3', 'bytes=0-1,4-5'):
            with self.assertRaises(urllib.error.HTTPError) as exc:
                self.request(path, Range=value)
            self.assertEqual(exc.exception.code, 416)

    def test_source_change_wrong_key_and_traversal(self):
        for path in ('/', '/wrong/manifest.json', '/secret/file/../../etc/passwd', '/secret/file/99999'):
            with self.assertRaises(urllib.error.HTTPError) as exc:
                self.request(path)
            self.assertEqual(exc.exception.code, 404)
        (self.root/'example.bin').write_bytes(b'changed')
        with self.assertRaises(urllib.error.HTTPError) as exc:
            self.request('/secret/file/'+str(self.index))
        self.assertEqual(exc.exception.code, 409)


if __name__ == '__main__':
    unittest.main()
