"""Exercise the compiled Windows updater in its own Proton prefix, never the game."""
import configparser
import functools
from http.server import ThreadingHTTPServer
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from launcher_release import publish
from serve_windows_bundle import Handler

ROOT=Path(__file__).resolve().parents[1]

class UpdateServerTests(unittest.TestCase):
    def test_routes_are_bounded_and_release_is_immutable(self):
        with tempfile.TemporaryDirectory() as tmp:
            feed=Path(tmp)/'feed'
            version=publish(feed,b'GUI one',b'helper one')
            self.assertEqual(version,publish(feed,b'GUI one',b'helper one'))
            package=Path(tmp)/'launcher.zip';package.write_bytes(b'PK')
            handler=functools.partial(Handler,route='/key/launcher.zip',bundle=package,update_root=feed,update_route='/key/updates')
            with ThreadingHTTPServer(('127.0.0.1',0),handler) as server:
                worker=threading.Thread(target=server.serve_forever);worker.start()
                base=f'http://127.0.0.1:{server.server_port}'
                try:
                    for relative in ('latest.ini','latest.sig',f'releases/{version}/launcher-ui.exe',f'releases/{version}/fh6-client.exe'):
                        with urllib.request.urlopen(base+'/key/updates/'+relative) as result:
                            self.assertEqual(result.read(),(feed/relative).read_bytes())
                    for route in ('/','/key/updates/','/key/updates/../launcher.ini','/key/updates/latest.ini?x=1',f'/key/updates/releases/{version}/release.ini','/key/updates/update-signing-key.pem'):
                        with self.assertRaises(urllib.error.HTTPError) as error:
                            urllib.request.urlopen(base+route)
                        self.assertEqual(error.exception.code,404)
                        error.exception.close()
                finally:server.shutdown();worker.join()

@unittest.skipUnless(os.environ.get('FH6_RUN_UPDATER_TESTS')=='1','compiled updater needs isolated Proton execution')
class NativeUpdaterTests(unittest.TestCase):
    def test_signed_upgrade_tamper_interruption_and_offline(self):
        proton=Path.home()/'.local/share/Steam/steamapps/common/Proton - Experimental/proton'
        prefix=Path('/tmp/fh6-launcher-updater-tests');prefix.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='fh6-update-fixture-') as tmp:
            base=Path(tmp);feed=base/'feed';client=base/'client';client.mkdir()
            gui=(ROOT/'build/ForzaMultiplayer.exe').read_bytes();helper=(ROOT/'build/spawn_once.exe').read_bytes()
            first=publish(feed,gui,helper)
            shutil.copytree(feed/'releases',client/'releases')
            settings=client/'launcher.ini';state=client/'update-state.ini'
            state.write_text('[update]\ncurrent='+first+'\n')
            original='[launcher]\ngame=C:\\Games\\Forza.exe\nroom=preserve-me\n'
            handler=functools.partial(Handler,route='/key/package.zip',bundle=ROOT/'build/forza-multiplayer-windows.zip',update_root=feed,update_route='/key/updates')
            env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(prefix),'WINEDEBUG':'-all','PROTON_USE_XALIA':'0'}
            def invoke(expected):
                command=[str(proton),'run',str(ROOT/'build/launcher-starter.exe'),'--update-fixture','Z:'+str(client).replace('/','\\')]
                result=subprocess.run(command,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=90)
                self.assertEqual(result.returncode,expected,result.stdout.decode(errors='replace')[-2000:])
            def current():
                data=configparser.ConfigParser();data.read(state,encoding='utf-8-sig');return data['update']['current']
            with ThreadingHTTPServer(('127.0.0.1',0),handler) as server:
                worker=threading.Thread(target=server.serve_forever);worker.start()
                url=f'http://127.0.0.1:{server.server_port}/key/updates'
                original+='update_url='+url+'\n';settings.write_text(original)
                try:
                    invoke(0);self.assertEqual(current(),first)
                    second=publish(feed,gui+b'next-test-release',helper)
                    invoke(0);self.assertEqual(current(),second)
                    self.assertTrue((client/'releases'/first/'launcher-ui.exe').exists())
                    self.assertEqual(settings.read_text(),original)
                    third=publish(feed,gui+b'third-test-release',helper)
                    binary=feed/'releases'/third/'fh6-client.exe';saved=binary.read_bytes()
                    binary.write_bytes(saved[:100])  # Interrupted/truncated HTTP body.
                    invoke(3);self.assertEqual(current(),second)
                    binary.write_bytes(b'x'*len(saved))  # Correct size, wrong hash.
                    invoke(3);self.assertEqual(current(),second)
                    binary.write_bytes(saved)
                    sig=feed/'latest.sig';signature=sig.read_bytes();sig.write_bytes(b'x'*256)
                    invoke(3);self.assertEqual(current(),second)
                    sig.write_bytes(signature)
                    invoke(0);self.assertEqual(current(),third)
                finally:server.shutdown();worker.join()
            invoke(3);self.assertEqual(current(),third)  # Host offline, installed release usable.
            (client/'releases'/third/'launcher-ui.exe').write_bytes(b'corrupt')
            invoke(1)  # Refuse a corrupted cached release even offline.

if __name__=='__main__':unittest.main()
