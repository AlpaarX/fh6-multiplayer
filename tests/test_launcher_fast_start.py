import configparser
import hashlib
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

import run_launcher


class LocalBuildTests(unittest.TestCase):
    def test_local_pair_bypasses_feed_without_changing_settings_or_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            build = root / 'build'
            feed = build / 'launcher-updates'
            feed.mkdir(parents=True)
            manifest = feed / 'latest.ini'
            manifest.write_text('deliberately unavailable published release')
            pair = (b'current gui', b'proven startup helper')
            for name, blob in zip(('launcher-ui.exe', 'fh6-client.exe'), pair):
                (build / name).write_bytes(blob)
            state = root / 'launcher-state'
            state.mkdir()
            settings = state / 'launcher.ini'
            settings.write_text('[launcher]\nserver=existing-server\n')
            with patch.object(run_launcher, 'ROOT', root):
                folder, selected_state = run_launcher.prepare(local_build=True)
                repeated, _ = run_launcher.prepare(local_build=True)
                self.assertEqual(folder, repeated)
                self.assertEqual(selected_state, state)
                self.assertEqual((folder / 'ForzaMultiplayer.exe').read_bytes(), pair[0])
                self.assertEqual((folder / 'fh6-client.exe').read_bytes(), pair[1])
                self.assertEqual(folder.name, hashlib.sha256(b''.join(pair)).hexdigest()[:16])
                with self.assertRaises(configparser.Error):
                    run_launcher.prepare()
            self.assertEqual(manifest.read_text(), 'deliberately unavailable published release')
            self.assertEqual(settings.read_text(), '[launcher]\nserver=existing-server\n')

    def test_local_build_requires_production_pair(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'build').mkdir()
            (root / 'build' / 'ForzaMultiplayer.exe').write_bytes(b'fixture')
            (root / 'build' / 'spawn_once.exe').write_bytes(b'fixture helper')
            with patch.object(run_launcher, 'ROOT', root):
                with self.assertRaises(FileNotFoundError):
                    run_launcher.prepare(local_build=True)

    def test_local_build_flag_survives_systemd_handoff(self):
        with tempfile.TemporaryDirectory() as tmp:
            with patch.object(run_launcher, 'ROOT', Path(tmp)), \
                 patch.object(sys, 'argv', ['launcher', '--local-build']), \
                 patch.object(run_launcher, 'owned_images', return_value=()), \
                 patch.object(run_launcher, 'owned_helpers', return_value=()), \
                 patch.object(run_launcher.subprocess, 'run', side_effect=[Mock(returncode=1), Mock(returncode=0)]) as run:
                self.assertEqual(run_launcher.main(), 0)
            forwarded = run.call_args_list[-1].args[0]
            self.assertEqual(forwarded[0], 'systemd-run')
            self.assertIn('--foreground', forwarded)
            self.assertIn('--local-build', forwarded)

    def test_update_reload_preserves_local_build_selection(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            proton = root / 'proton'
            proton.touch()
            prefix = root / 'prefix'
            prefix.mkdir()
            state = root / 'state'
            state.mkdir()
            old, new = root / 'old', root / 'new'
            old.mkdir()
            new.mkdir()
            commands = []

            def spawn(command, **kwargs):
                commands.append(command)
                if len(commands) == 1:
                    (state / 'launcher-reload.request').touch()
                return Mock(poll=Mock(return_value=0))

            with patch.object(sys, 'argv', ['launcher', '--foreground', '--local-build', '--proton', str(proton), '--prefix', str(prefix)]), \
                 patch.object(run_launcher, 'prepare', side_effect=[(old, state), (new, state)]) as prepare, \
                 patch.object(run_launcher, 'game_alive', return_value=True), \
                 patch.object(run_launcher, 'owned_helpers', return_value=()), \
                 patch.object(run_launcher.subprocess, 'Popen', side_effect=spawn):
                self.assertEqual(run_launcher.main(), 0)
            self.assertEqual(len(commands), 2)
            self.assertEqual(Path(commands[1][2]), new / 'ForzaMultiplayer.exe')
            self.assertTrue(all(call.kwargs == {'local_build': True} for call in prepare.call_args_list))


class StartupRequestTests(unittest.TestCase):
    def check_handoff(self, explicit_request):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            proton = root / 'proton'
            proton.touch()
            prefix = root / 'prefix'
            prefix.mkdir()
            folder = root / 'staged'
            folder.mkdir()
            state = root / 'state'
            state.mkdir()
            gui_count = 0
            gui_commands = []

            def spawn(command, **kwargs):
                nonlocal gui_count
                if command[0] == 'steam':
                    return Mock()
                gui_count += 1
                gui_commands.append(command)
                if gui_count == 1:
                    if explicit_request:
                        (state / 'start-game.request').write_text('start\n')
                    return Mock(poll=Mock(return_value=None))
                return Mock(poll=Mock(return_value=0))

            with patch.object(sys, 'argv', ['launcher', '--foreground', '--local-build', '--proton', str(proton), '--prefix', str(prefix)]), \
                 patch.object(run_launcher, 'prepare', return_value=(folder, state)), \
                 patch.object(run_launcher, 'game_alive', return_value=False), \
                 patch.object(run_launcher, 'steam_launch_pending', side_effect=[False, True]), \
                 patch.object(run_launcher, 'owned_images', return_value=(123,)), \
                 patch.object(run_launcher, 'owned_helpers', return_value=()), \
                 patch.object(run_launcher, 'await_game', return_value=True), \
                 patch.object(run_launcher, 'launcher_startup', return_value=0) as startup, \
                 patch.object(run_launcher.subprocess, 'run', return_value=Mock(returncode=0)), \
                 patch.object(run_launcher.subprocess, 'Popen', side_effect=spawn):
                self.assertEqual(run_launcher.main(), 0)
            self.assertEqual(startup.call_count, int(explicit_request))
            self.assertEqual(len(gui_commands), 2)
            self.assertNotIn('--background', gui_commands[0])
            self.assertIn('--background', gui_commands[1])
            if explicit_request:
                self.assertGreater(startup.call_args.args[-1], 0)

    def test_launcher_start_request_runs_startup(self):
        self.check_handoff(True)

    def test_direct_steam_handoff_preserves_normal_startup(self):
        self.check_handoff(False)

    def test_launcher_startup_no_longer_requires_research_environment(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            with patch.dict(os.environ, {}, clear=True), \
                 patch.object(run_launcher.subprocess, 'run', return_value=Mock(returncode=0)) as run:
                self.assertEqual(run_launcher.launcher_startup(root, root / 'proton', root / 'prefix', root, 100), 0)
            command = run.call_args.args[0]
            self.assertEqual(command[-2], '--startup')
            self.assertEqual(int(command[-1]), 116444737000000000)


if __name__ == '__main__':
    unittest.main()
