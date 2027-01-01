"""Credential-free generic client artifact acceptance, independent of live binaries."""
import configparser
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile
from release import client_release


class ClientReleaseTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.launcher = self.root / 'launcher-ui.exe';self.launcher.write_bytes(b'fixture launcher')
        self.client = self.root / 'fh6-client.exe';self.client.write_bytes(b'fixture production client')
        self.notice = self.root / 'LICENSE.txt';self.notice.write_bytes(b'fixture MinHook license')
        self.patch_notice = patch.object(client_release, 'NOTICE', self.notice)
        self.patch_notice.start();self.addCleanup(self.patch_notice.stop)

    def test_allowlisted_manifest_hashes_and_generic_settings(self):
        # Secret-shaped neighboring files must never be discovered by packaging.
        for name in ('update-signing-key.pem', 'server-auth.ini', 'lan-room.json', 'launcher.ini'):
            (self.root / name).write_bytes(b'PRIVATE-NEIGHBOR-FIXTURE-DO-NOT-PACKAGE')
        data = client_release.release_bytes('0.1.0-preview.1', self.launcher, self.client)
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            self.assertEqual(set(archive.namelist()), {'ForzaMultiplayer.exe', 'fh6-client.exe',
                             'launcher.ini', 'README.txt', 'THIRD-PARTY-NOTICES.txt', 'release.json'})
            manifest = json.loads(archive.read('release.json'))
            self.assertFalse(manifest['signed'])
            self.assertFalse(manifest['compatibility']['automatic_updates'])
            self.assertEqual(manifest['compatibility']['protocols'], [1, 2])
            self.assertEqual(archive.read('ForzaMultiplayer.exe'), self.launcher.read_bytes())
            self.assertEqual(archive.read('fh6-client.exe'), self.client.read_bytes())
            settings = configparser.ConfigParser();settings.read_string(archive.read('launcher.ini').decode())
            self.assertEqual(settings['launcher']['server'], '127.0.0.1')
            self.assertEqual(settings['launcher']['room'], '')
            self.assertEqual(settings['launcher']['client_mode'], 'legacy')
            self.assertFalse(set(settings['launcher']) & {'token', 'identity', 'auth_file', 'update_url'})
            for name, metadata in manifest['files'].items():
                blob = archive.read(name)
                self.assertEqual(metadata, {'size': len(blob), 'sha256': hashlib.sha256(blob).hexdigest()})
                self.assertNotIn(b'PRIVATE-NEIGHBOR-FIXTURE-DO-NOT-PACKAGE', blob)
                self.assertNotIn(str(self.root).encode(), blob)

    def test_deterministic_and_immutable_versioned_outputs(self):
        args = ('0.1.0-preview.1', self.launcher, self.client)
        self.assertEqual(client_release.release_bytes(*args), client_release.release_bytes(*args))
        path = client_release.build(*args, self.root / 'out')
        original = path.read_bytes()
        self.assertEqual(path, client_release.build(*args, self.root / 'out'))
        self.assertEqual(path.with_suffix('.zip.sha256').read_text(),
                         hashlib.sha256(original).hexdigest() + '  ' + path.name + '\n')
        self.client.write_bytes(b'new client under old version')
        with self.assertRaisesRegex(ValueError, 'different contents'):
            client_release.build(*args, self.root / 'out')
        self.assertEqual(path.read_bytes(), original)

    def test_invalid_version_missing_empty_directory_and_symlink_inputs_refused(self):
        for version in ('../escape', '1.0', '1.0.0\n', '1.0.0/secret'):
            with self.subTest(version=version), self.assertRaises(ValueError):
                client_release.release_bytes(version, self.launcher, self.client)
        for bad in (self.root / 'missing', self.root):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                client_release.release_bytes('0.1.0', bad, self.client)
        empty = self.root / 'empty.exe';empty.touch()
        with self.assertRaises(ValueError):
            client_release.release_bytes('0.1.0', empty, self.client)
        linked = self.root / 'link.exe';linked.symlink_to(self.launcher)
        with self.assertRaisesRegex(ValueError, 'symlink'):
            client_release.release_bytes('0.1.0', linked, self.client)
        self.notice.unlink();self.notice.symlink_to(self.launcher)
        with self.assertRaisesRegex(ValueError, 'symlink'):
            client_release.release_bytes('0.1.0', self.launcher, self.client)

    def test_input_size_limit(self):
        # A sparse oversized file exercises the public artifact boundary without
        # reading or allocating more than the allowed input size.
        oversized = self.root / 'large.exe'
        with oversized.open('wb') as stream:
            stream.truncate(client_release.LIMIT + 1)
        with self.assertRaisesRegex(ValueError, 'at most'):
            client_release.release_bytes('0.1.0', oversized, self.client)


if __name__ == '__main__':
    unittest.main()
