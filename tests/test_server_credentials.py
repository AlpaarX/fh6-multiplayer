"""Exercise the endpoint-bound private credential codec used by the launcher."""
import ctypes
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Credentials(ctypes.Structure):
    _fields_ = [('identity', ctypes.c_char * 33), ('key', ctypes.c_char * 65)]


class ServerCredentialsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix='fh6-credential-tests-')
        path = Path(cls.temp.name)
        source = path/'fixture.c'
        source.write_text('''#include "launcher/server_credentials.h"
int read_private(const void *data,size_t count,const char *server,unsigned port,LauncherCredentials *out)
{ return launcher_credentials_read(data,count,server,port,out); }
''')
        library = path/'fixture.so'
        subprocess.run(['clang', '-std=c11', '-shared', '-fPIC', '-O2', '-Wall', '-Wextra', '-Werror', '-I'+str(ROOT/'src'), str(source), '-o', str(library)], check=True, capture_output=True)
        cls.library = ctypes.CDLL(str(library))
        cls.library.read_private.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_uint, ctypes.POINTER(Credentials)]
        cls.library.read_private.restype = ctypes.c_int

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def document(self):
        return b'[authentication]\nserver=127.0.0.1\nport=20067\nidentity='+b'12'*16+b'\nkey='+b'ab'*32+b'\n'

    def read(self, data, address=b'127.0.0.1', port=20067):
        value = Credentials()
        return self.library.read_private(data, len(data), address, port, ctypes.byref(value)), value

    def test_valid_crlf_comments_and_endpoint_binding(self):
        for data in (self.document(), b'; private\n'+self.document().replace(b'\n', b'\r\n')):
            ok, value = self.read(data)
            self.assertEqual(ok, 1)
            self.assertEqual(value.identity, b'12'*16)
            self.assertEqual(value.key, b'ab'*32)
        for address, port in ((b'127.0.0.2', 20067), (b'127.0.0.1', 20068)):
            ok, value = self.read(self.document(), address, port)
            self.assertEqual(ok, 0)
            self.assertEqual(value.key, b'')

    def test_missing_duplicate_unknown_or_malformed_private_values_fail_closed(self):
        data = self.document()
        invalid = [b'', data+b'key='+b'cd'*32+b'\n', data+b'room=secret\n',
                   data.replace(b'[authentication]', b'[other]'), data.replace(b'port=20067', b'port=0'),
                   data.replace(b'port=20067', b'port=65536'), data.replace(b'port=20067', b'port=20x67'),
                   data.replace(b'identity='+b'12'*16, b'identity=short'),
                   data.replace(b'key='+b'ab'*32, b'key='+b'zz'*32),
                   data.replace(b'key='+b'ab'*32, b'key='+b'0'*64),
                   data.replace(b'identity='+b'12'*16, b'identity='+b'0'*32),
                   data.replace(b'key='+b'ab'*32, b''), data.replace(b'127.0.0.1', b'127.0.0.1\0'),
                   data+b';'+b'x'*512, data+b'[authentication]\n']
        for invalid_data in invalid:
            with self.subTest(size=len(invalid_data)):
                ok, value = self.read(invalid_data)
                self.assertEqual(ok, 0)
                self.assertEqual(value.key, b'')
                self.assertEqual(value.identity, b'')


if __name__ == '__main__':
    unittest.main()
