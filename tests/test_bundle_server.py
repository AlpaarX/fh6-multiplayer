import functools
from http.server import ThreadingHTTPServer
from pathlib import Path
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from serve_windows_bundle import Handler


class BundleServerTests(unittest.TestCase):
    def test_custom_bundle_and_hidden_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            bundle=Path(directory)/'updated-launcher.zip';bundle.write_bytes(b'PK-example')
            handler=functools.partial(Handler, route='/secret/updated-launcher.zip', bundle=bundle)
            with ThreadingHTTPServer(('127.0.0.1',0),handler) as server:
                worker=threading.Thread(target=server.serve_forever);worker.start()
                base='http://127.0.0.1:'+str(server.server_port)
                try:
                    with urllib.request.urlopen(base+'/secret/updated-launcher.zip') as response:
                        self.assertEqual(response.read(),b'PK-example')
                        self.assertIn('updated-launcher.zip',response.headers['Content-Disposition'])
                    try:urllib.request.urlopen(base+'/')
                    except urllib.error.HTTPError as error:
                        self.assertEqual(error.code,404);error.close()
                    else:self.fail('Directory listing must be disabled')
                finally:server.shutdown();worker.join()


if __name__=='__main__':unittest.main()
