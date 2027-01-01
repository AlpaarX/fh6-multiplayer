"""Offline release isolation, deterministic artifacts, and consistent SQLite recovery."""
import hashlib
import io
import json
import contextlib
from contextlib import closing
import runpy
from pathlib import Path
import sqlite3
import tempfile
import unittest
from unittest.mock import patch
import zipfile
import run_launcher
from release.server_release import build, release_bytes
from release.sqlite_backup import copy_database


class ReleaseTests(unittest.TestCase):
    def test_server_archive_is_deterministic_allowlisted_and_self_describing(self):
        first = release_bytes('0.1.0-test')
        self.assertEqual(first, release_bytes('0.1.0-test'))
        with zipfile.ZipFile(io.BytesIO(first)) as archive:
            manifest = json.loads(archive.read('release.json'))
            self.assertFalse(manifest['signed'])
            self.assertEqual(manifest['compatibility']['capacity'], 2)
            self.assertEqual(manifest['compatibility']['supported_protocols'], [1, 2])
            self.assertEqual(manifest['compatibility']['supported_configurations'], [1, 2])
            self.assertEqual(set(archive.namelist()), {*manifest['files'], 'release.json'})
            self.assertFalse(any(('data/' in name and name != 'server/data/autoshow-b8c18ec8.json') or
                                 name.endswith(('.pem', '.sqlite3', '.log'))
                                 for name in archive.namelist()))
            for name, metadata in manifest['files'].items():
                blob = archive.read(name)
                self.assertEqual(metadata, {'size': len(blob), 'sha256': hashlib.sha256(blob).hexdigest()})

    def test_reused_version_cannot_replace_an_artifact(self):
        with tempfile.TemporaryDirectory() as temp:
            path = build('0.1.0', temp)
            self.assertEqual(build('0.1.0', temp), path)
            path.write_bytes(b'previous artifact')
            with self.assertRaisesRegex(ValueError, 'different contents'):
                build('0.1.0', temp)
            self.assertEqual(path.read_bytes(), b'previous artifact')
        for value in ('../escape', '1', '1.0.0\n', '1.0.0/evil'):
            with self.subTest(value=value), self.assertRaises(ValueError):
                release_bytes(value)

    def test_source_symlink_is_refused(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / 'outside').write_bytes(b'private data')
            (root / 'linked').symlink_to(root / 'outside')
            with patch('release.server_release.ROOT', root), patch('release.server_release.FILES', ('linked',)):
                with self.assertRaisesRegex(ValueError, 'ordinary allowlisted'):
                    release_bytes('0.1.0')

    def test_backup_includes_committed_wal_and_restores_without_overwrite(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source, backup, restored = (root / name for name in ('source.db', 'backup.db', 'restored.db'))
            with closing(sqlite3.connect(source)) as writer:
                writer.execute('PRAGMA journal_mode=WAL')
                writer.execute('CREATE TABLE progress(player TEXT PRIMARY KEY, credits INTEGER)')
                writer.execute('INSERT INTO progress VALUES(?,?)', ('fixture-player', 123))
                writer.commit()
                copy_database(source, backup)
                writer.execute('UPDATE progress SET credits=456')
                writer.commit()
                copy_database(backup, restored)
                with closing(sqlite3.connect(restored)) as result:
                    self.assertEqual(result.execute('SELECT credits FROM progress').fetchone(), (123,))
                    self.assertEqual(result.execute('PRAGMA integrity_check').fetchone(), ('ok',))
                with self.assertRaisesRegex(ValueError, 'new path'):
                    copy_database(backup, source)
                self.assertEqual(writer.execute('SELECT credits FROM progress').fetchone(), (456,))
            self.assertEqual(restored.stat().st_mode & 0o777, 0o600)

    def test_missing_or_non_database_source_does_not_create_destination(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            target = root / 'target.db'
            with self.assertRaises(ValueError):
                copy_database(root / 'absent', target)
            bad = root / 'bad';bad.write_bytes(b'not sqlite')
            with self.assertRaises(sqlite3.DatabaseError):
                copy_database(bad, target)
            self.assertFalse(target.exists())

    def test_linux_prefers_production_helper_but_fixture_retains_diagnostic_path(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp);build_dir = root / 'build';build_dir.mkdir()
            for name, value in (('ForzaMultiplayer.exe', b'research gui'), ('launcher-ui.exe', b'production gui'),
                                ('fh6-client.exe', b'production'), ('spawn_once.exe', b'diagnostic')):
                (build_dir / name).write_bytes(value)
            for name in ('launcher-state', 'launcher-state-fixture'):
                state = root / name;state.mkdir();(state / 'launcher.ini').touch()
            with patch.object(run_launcher, 'ROOT', root):
                production, _ = run_launcher.prepare()
                fixture, _ = run_launcher.prepare(True)
                self.assertEqual((production / 'ForzaMultiplayer.exe').read_bytes(), b'production gui')
                self.assertEqual((fixture / 'ForzaMultiplayer.exe').read_bytes(), b'research gui')
                self.assertEqual((production / 'fh6-client.exe').read_bytes(), b'production')
                self.assertEqual((fixture / 'fh6-client.exe').read_bytes(), b'diagnostic')
                (build_dir / 'fh6-client.exe').unlink()
                compatibility, _ = run_launcher.prepare()
                self.assertEqual((compatibility / 'fh6-client.exe').read_bytes(), b'diagnostic')

    def test_existing_private_publisher_packages_production_helper_with_mocked_signer(self):
        import launcher_release
        script = Path(__file__).resolve().parents[1] / 'tools/build_launcher_package.py'
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp);(root / 'tools').mkdir();(root / 'build').mkdir()
            copied = root / 'tools/build_launcher_package.py';copied.write_text(script.read_text())
            for name, data in (('ForzaMultiplayer.exe', b'research gui'), ('launcher-ui.exe', b'gui'),
                               ('fh6-client.exe', b'production'), ('spawn_once.exe', b'diagnostic'), ('launcher-starter.exe', b'starter')):
                (root / 'build' / name).write_bytes(data)
            notice = root / 'vendor/minhook/LICENSE.txt';notice.parent.mkdir(parents=True);notice.write_text('fixture notice')
            (root / 'lan-room.json').write_text(json.dumps({'server': '127.0.0.1', 'port': 20067, 'room': '1' * 32}))
            (root / 'launcher-update-host.json').write_text(json.dumps({'token': 'fixture-token'}))
            version = 'a' * 64
            def fake_publish(feed, gui, client):
                self.assertEqual((gui, client), (b'gui', b'production'))
                directory = feed / 'releases' / version;directory.mkdir(parents=True)
                (directory / 'fh6-client.exe').write_bytes(client)
                (directory / 'launcher-ui.exe').write_bytes(gui)
                return version
            with patch.object(launcher_release, 'publish', side_effect=fake_publish), contextlib.redirect_stdout(io.StringIO()):
                runpy.run_path(str(copied), run_name='__main__')
            with zipfile.ZipFile(root / 'build/forza-multiplayer-windows.zip') as archive:
                client = archive.read(f'forza-multiplayer-windows/releases/{version}/fh6-client.exe')
                self.assertEqual(client, b'production')
                self.assertFalse(any(name.endswith('.pem') for name in archive.namelist()))

    def test_clean_linux_source_needs_no_private_lan_room_file(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp);build_dir=root/'build';build_dir.mkdir()
            (build_dir/'launcher-ui.exe').write_bytes(b'generic gui')
            (build_dir/'fh6-client.exe').write_bytes(b'generic helper')
            with patch.object(run_launcher, 'ROOT', root):
                folder, state=run_launcher.prepare()
            settings=(state/'launcher.ini').read_text()
            self.assertIn('server=127.0.0.1', settings)
            self.assertIn('room=\n', settings)
            self.assertFalse((root/'lan-room.json').exists())
            self.assertEqual((folder/'ForzaMultiplayer.exe').read_bytes(), b'generic gui')

    def test_linux_can_use_published_pair_without_local_build_files(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            blobs = (b'published gui', b'published client')
            hashes = [hashlib.sha256(blob).hexdigest() for blob in blobs]
            version = hashlib.sha256(('FH6MP-release-1\n' + '\n'.join(hashes)).encode()).hexdigest()
            feed = root / 'build/launcher-updates';folder = feed / 'releases' / version;folder.mkdir(parents=True)
            text = '[release]\nversion=' + version + '\n'
            for name, blob, digest in zip(('launcher-ui.exe', 'fh6-client.exe'), blobs, hashes):
                (folder / name).write_bytes(blob)
                text += f'[{name}]\nsize={len(blob)}\nsha256={digest}\n'
            (feed / 'latest.ini').write_text(text)
            state = root / 'launcher-state';state.mkdir();(state / 'launcher.ini').touch()
            with patch.object(run_launcher, 'ROOT', root):
                result, _ = run_launcher.prepare()
            self.assertEqual((result / 'fh6-client.exe').read_bytes(), blobs[1])


if __name__ == '__main__':
    unittest.main()
