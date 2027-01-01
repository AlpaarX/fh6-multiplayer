import configparser
from contextlib import redirect_stdout
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import configure_server_profile as setup


class ProfileInstallTests(unittest.TestCase):
    def test_preview_running_game_refusal_preserved_original_and_stable_identity(self):
        with tempfile.TemporaryDirectory() as tmp, redirect_stdout(io.StringIO()):
            game = Path(tmp)
            original = b'fixture original DLL'
            proxy = game / 'new.dll'
            proxy.write_bytes(b'fixture startup provider')
            (game / 'PlayFabGameSave.dll').write_bytes(original)
            launcher = game / 'launcher.ini'
            launcher.write_text('[launcher]\nname=Driver\nroom=existing\n')
            options = (game, proxy, 'server', 'http://127.0.0.1:20068/v1/profile', '1' * 32, r'C:\PrivateProfiles')
            with patch.object(setup, 'ORIGINAL_SHA256', hashlib.sha256(original).hexdigest()):
                setup.install(*options)
                self.assertFalse((game / 'fh6-server-profile.ini').exists())
                with patch.object(setup, 'game_running', return_value=True), self.assertRaisesRegex(ValueError, 'Close the game'):
                    setup.install(*options, apply=True)
                self.assertEqual((game / 'PlayFabGameSave.dll').read_bytes(), original)
                with patch.object(setup, 'game_running', return_value=False):
                    setup.install(*options, apply=True, launcher_config=launcher)
                    first = configparser.ConfigParser()
                    first.read(game / 'fh6-server-profile.ini', encoding='utf-16')
                    setup.install(*options, apply=True, launcher_config=launcher)
                    second = configparser.ConfigParser()
                    second.read(game / 'fh6-server-profile.ini', encoding='utf-16')
                    self.assertEqual(first['profile']['token'], second['profile']['token'])
                    self.assertEqual(first['profile']['cache'], second['profile']['cache'])
                    self.assertEqual((game / 'PlayFabGameSave_xbox.dll').read_bytes(), original)
                    settings = configparser.ConfigParser()
                    settings.read(launcher)
                    self.assertEqual(settings['launcher']['name'], 'Driver')
                    self.assertEqual(settings['launcher']['server_profiles'], '1')
                    setup.install(game, proxy, 'xbox', *options[3:], apply=True, launcher_config=launcher)
                    second.read(game / 'fh6-server-profile.ini', encoding='utf-16')
                    self.assertEqual(second['profile']['mode'], 'xbox')
                    self.assertEqual(first['profile']['token'], second['profile']['token'])
                    settings.read(launcher)
                    self.assertEqual(settings['launcher']['server_profiles'], '0')

    def test_unknown_dll_is_never_replaced(self):
        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp)
            (game / 'PlayFabGameSave.dll').write_bytes(b'unknown')
            with self.assertRaisesRegex(ValueError, 'Unsupported original'):
                setup.install(game, game / 'new.dll', 'server', 'http://127.0.0.1:20068/v1/profile', '1' * 32, r'C:\Profiles', True)
            self.assertEqual((game / 'PlayFabGameSave.dll').read_bytes(), b'unknown')
