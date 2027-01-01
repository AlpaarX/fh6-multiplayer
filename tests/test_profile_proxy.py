"""Opt-in native save-provider checks; isolated prefix and database, no game launch."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from profile_server import ProfileStore, ThreadingHTTPServer, handler


@unittest.skipUnless(os.environ.get('FH6_RUN_PROFILE_TESTS') == '1', 'opt-in isolated Windows save-provider test')
class ProfileProxyTests(unittest.TestCase):
    def test_native_callbacks_persistence_failed_upload_recovery_and_xbox_forwarding(self):
        subprocess.run(['make', 'profile-proxy', 'build/test_profile_proxy.exe', 'build/profile_original_fixture.dll'], cwd=ROOT, check=True, stdout=subprocess.PIPE)
        prefix = Path('/tmp/fh6-profile-tests')
        prefix.mkdir(exist_ok=True)
        proton = Path.home() / '.local/share/Steam/steamapps/common/Proton - Experimental/proton'
        env = {**os.environ, 'STEAM_COMPAT_CLIENT_INSTALL_PATH': str(Path.home() / '.local/share/Steam'),
               'STEAM_COMPAT_DATA_PATH': str(prefix), 'WINEDEBUG': '-all', 'PROTON_USE_XALIA': '0',
               'WINEDLLOVERRIDES': 'PlayFabGameSave,PlayFabGameSave_xbox,xgameruntime=n'}
        with tempfile.TemporaryDirectory(prefix='fh6-profile-fixture-') as tmp:
            folder = Path(tmp)
            store = ProfileStore(folder / 'profiles.sqlite3')
            base = handler(store, '1' * 32)
            fail_upload = threading.Event()

            class Handler(base):
                def do_PUT(self):
                    if fail_upload.is_set():
                        self.respond(503)
                    else:
                        super().do_PUT()

            server = ThreadingHTTPServer(('127.0.0.1', 0), Handler)
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                original = ROOT.parent/'Forza Horizon 6/game/PlayFabGameSave_xbox.dll'
                if not original.exists():
                    original = ROOT.parent/'Forza Horizon 6/game/PlayFabGameSave.dll'
                for source, name in ((ROOT / 'build/PlayFabGameSave.dll', 'PlayFabGameSave.dll'),
                                     (ROOT / 'build/test_profile_proxy.exe', 'test_profile_proxy.exe'),
                                     (original, 'PlayFabGameSave_xbox.dll'),
                                     *((ROOT.parent/'Forza Horizon 6/game' / name, name) for name in ('xgameruntime.dll', 'libHttpClient.dll', 'PlayFabCore.dll'))):
                    shutil.copyfile(source, folder / name)
                cache = r'C:\FH6ProfileFixture' + '\\' + folder.name
                (folder / 'fh6-server-profile.ini').write_text(
                    f'[profile]\nmode=server\nendpoint=http://127.0.0.1:{server.server_port}/v1/profile\n' +
                    'token=' + '2' * 64 + '\nroom=' + '1' * 32 + '\ncache=' + cache + '\n')

                def run(extra=None):
                    result = subprocess.run([str(proton), 'runinprefix', str(folder / 'test_profile_proxy.exe')],
                                            cwd=folder, env={**env, **(extra or {})}, timeout=60,
                                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                    self.assertEqual(result.returncode, 0, result.stdout + (folder / 'fh6-profile.log').read_text())
                    return result.stdout

                run()
                run()
                run({'FH6_PROFILE_ADD_OPTIONS': '1'})
                run({'FH6_PROFILE_ADD_OPTIONS': '2'})
                fail_upload.set()
                run({'FH6_PROFILE_EXPECT_UPLOAD_FAILURE': '1'})
                fail_upload.clear()
                run()
                with store.connect() as db:
                    rows = db.execute('SELECT revision,snapshot FROM profiles').fetchall()
                self.assertEqual(len(rows), 1)
                self.assertEqual(rows[0][0], 6)  # Includes both recovery-option sessions.
                self.assertIn(b'money=12 xp=34 garage=56\n', rows[0][1])
                self.assertIn('recovered-pending-upload', (folder / 'fh6-profile.log').read_text())
                # Xbox mode forwards even APIs with more than four arguments.
                shutil.copyfile(ROOT / 'build/profile_original_fixture.dll', folder / 'PlayFabGameSave_xbox.dll')
                (folder / 'fh6-server-profile.ini').write_text('[profile]\nmode=xbox\n')
                self.assertIn('PROFILE_XBOX_FORWARD_TEN_ARGUMENTS=PASS', run({'FH6_PROFILE_FORWARD_TEST': '1'}))
            finally:
                server.shutdown()
                server.server_close()
