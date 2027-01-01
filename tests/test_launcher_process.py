import unittest
from unittest.mock import patch,Mock
import run_launcher
import sys
import tempfile
import hashlib
from pathlib import Path
from run_launcher import ROOT, game_process, handoff_allowed, image_matches, launch_waiting, prefix_processes, service_action


class LauncherProcessTests(unittest.TestCase):
    def test_windows_image_identity_and_directory_boundary(self):
        root = Path('/home/test/launcher-runs')
        self.assertTrue(image_matches('Z:\\home\\test\\launcher-runs\\abc\\ForzaMultiplayer.exe', 'ForzaMultiplayer.exe', root))
        self.assertTrue(image_matches('z:/HOME/test/launcher-runs/abc/FH6-CLIENT.EXE', 'fh6-client.exe', root))
        self.assertFalse(image_matches('Z:/home/test/launcher-runs-other/abc/fh6-client.exe', 'fh6-client.exe', root))
        self.assertFalse(image_matches('Z:/elsewhere/fh6-client.exe', 'fh6-client.exe', root))
        self.assertFalse(image_matches('Z:/home/test/launcher-runs/abc/forzahorizon6.exe', 'ForzaMultiplayer.exe', root))

    def test_stale_scope_reopens_but_native_owner_is_never_stopped(self):
        self.assertEqual(service_action(True, False, False, 120), 'restart')
        self.assertEqual(service_action(True, False, True, 120), 'cleanup')
        self.assertEqual(service_action(True, True, True, 120), 'activate')
        self.assertEqual(service_action(True, True, False, 120), 'activate')
        self.assertEqual(service_action(True, False, False, 1), 'starting')
        self.assertEqual(service_action(False, False, False, 0), 'start')
        self.assertEqual(service_action(True, False, False, 120, launch_pending=True), 'starting')

    def test_handoff_never_releases_active_helper_or_running_game(self):
        for requested,pending in ((True,False),(False,True),(True,True)):
            self.assertTrue(handoff_allowed(True,False,False,requested,pending))
            self.assertFalse(handoff_allowed(True,True,False,requested,pending))
            self.assertFalse(handoff_allowed(True,False,True,requested,pending))
            self.assertFalse(handoff_allowed(False,False,False,requested,pending))
        self.assertFalse(handoff_allowed(True,False,False,False,False))

    def test_only_exact_prefix_game_and_pending_steam_launch_are_detected(self):
        with tempfile.TemporaryDirectory() as tmp:
            proc=Path(tmp);prefix=proc/'target-prefix'
            target=str(ROOT.parent/'Forza Horizon 6/game/forzahorizon6_loader.exe')
            pending=['python3','/Steam/proton','waitforexitandrun',target]
            game=['Z:\\Games\\Forza Horizon 6\\game\\forzahorizon6.exe']
            unrelated=['unrelated.exe']
            commands=(pending,game,pending,unrelated)
            for i,args in enumerate(commands):
                folder=proc/str(i+1);folder.mkdir()
                (folder/'cmdline').write_bytes(('\0'.join(args)+'\0').encode())
                value=str(prefix) if i!=2 else str(proc/'other-prefix')
                (folder/'environ').write_bytes(('STEAM_COMPAT_DATA_PATH='+value+'\0').encode())
            found=list(prefix_processes(prefix,proc))
            self.assertEqual(len(found),2)
            self.assertEqual(sum(game_process(args) for args in found),1)
            self.assertEqual(sum('waitforexitandrun' in args for args in found),1)
            self.assertFalse(game_process([target]))  # Loader is not the game.

    def test_proton_parent_alone_is_not_a_pending_launch_after_game_exit(self):
        command=['python3','proton','waitforexitandrun',str(ROOT.parent/'Forza Horizon 6/game/forzahorizon6_loader.exe')]
        waiter=['/Steam/Proton/files/bin/wineserver','-w']
        self.assertFalse(launch_waiting([command]))
        self.assertFalse(launch_waiting([waiter]))
        self.assertTrue(launch_waiting([command,waiter]))


if __name__ == '__main__':
    unittest.main()


class LocalReloadTests(unittest.TestCase):
    def test_linux_selects_published_pair_over_unpublished_local_build(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);build=root/'build';build.mkdir()
            (build/'ForzaMultiplayer.exe').write_bytes(b'local gui')
            (build/'spawn_once.exe').write_bytes(b'local helper')
            blobs=(b'published gui',b'published helper')
            hashes=[hashlib.sha256(blob).hexdigest() for blob in blobs]
            version=hashlib.sha256(('FH6MP-release-1\n'+'\n'.join(hashes)).encode()).hexdigest()
            feed=build/'launcher-updates';release=feed/'releases'/version;release.mkdir(parents=True)
            manifest='[release]\nversion='+version+'\n'
            for name,blob,digest in zip(('launcher-ui.exe','fh6-client.exe'),blobs,hashes):
                (release/name).write_bytes(blob)
                manifest+=f'[{name}]\nsize={len(blob)}\nsha256={digest}\n'
            (feed/'latest.ini').write_text(manifest)
            state=root/'launcher-state';state.mkdir();(state/'launcher.ini').touch()
            with patch.object(run_launcher,'ROOT',root):
                folder,_=run_launcher.prepare()
                self.assertEqual((folder/'ForzaMultiplayer.exe').read_bytes(),blobs[0])
                self.assertEqual((folder/'fh6-client.exe').read_bytes(),blobs[1])
                self.assertEqual((folder/'release-id').read_text().strip(),version)
                (release/'fh6-client.exe').write_bytes(b'corrupted helper')
                with self.assertRaisesRegex(RuntimeError,'integrity check failed'):
                    run_launcher.prepare()

    def test_check_updates_reopens_latest_pair_after_gui_exits(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);proton=root/'proton';proton.touch();prefix=root/'prefix';prefix.mkdir()
            old=root/'old';old.mkdir();new=root/'new';new.mkdir();state=root/'state';state.mkdir()
            calls=[]
            def spawn(command,**kwargs):
                calls.append(command)
                if len(calls)==1:(state/'launcher-reload.request').touch()
                return Mock(poll=Mock(return_value=0))
            with patch.object(sys,'argv',['launcher','--foreground','--proton',str(proton),'--prefix',str(prefix)]), \
                 patch.object(run_launcher,'prepare',side_effect=[(old,state),(new,state)]) as prepare, \
                 patch.object(run_launcher,'game_alive',return_value=True), \
                 patch.object(run_launcher,'owned_helpers',return_value=iter(())), \
                 patch.object(run_launcher.subprocess,'Popen',side_effect=spawn):
                self.assertEqual(run_launcher.main(),0)
            self.assertEqual(prepare.call_count,2)
            self.assertEqual(Path(calls[0][2]),old/'ForzaMultiplayer.exe')
            self.assertEqual(Path(calls[1][2]),new/'ForzaMultiplayer.exe')
            self.assertFalse((state/'launcher-reload.request').exists())
