"""Post-live-proof trusted Autoshow import, server bootstrap and packaging."""
from dataclasses import replace
import io
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from server.auth import AuthRelay, SUPPORTED_BUILD
from server.config import load_config, ConfigError
from server.package import package
from server.services.catalogue import load_catalogue, validate_catalogue, validate_rows, MAX_MANIFEST_BYTES
from server.services.economy import EconomyStore
from release.server_release import release_bytes

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT/'server/data/autoshow-b8c18ec8.json'
ROOM, PLAYER = '11'*32, '22'*32


class AutoshowCatalogueTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.document = {'schema': 1, 'game_sha256': SUPPORTED_BUILD.hex(),
                         'source_kind': 'native-autoshow', 'models': [{'model': 1064, 'price': 20000}]}

    def test_shipped_manifest_matches_live_build_and_native_purchase(self):
        manifest = load_catalogue(MANIFEST)
        self.assertEqual(manifest['game_sha256'], SUPPORTED_BUILD.hex())
        self.assertEqual(len(manifest['models']), 498)
        self.assertEqual(next(row['price'] for row in manifest['models'] if row['model'] == 1064), 20000)

    def test_strict_manifest_fields_and_ranges(self):
        invalid = [None, {}, {**self.document, 'schema': True}, {**self.document, 'schema': 2},
                   {**self.document, 'source_kind': 'client-quote'}, {**self.document, 'extra': 1}]
        for digest in ('a'*63, 'g'*64, 'A'*64, None, 1):
            invalid.append({**self.document, 'game_sha256': digest})
        for document in invalid:
            with self.subTest(document=document), self.assertRaises(ValueError):
                validate_catalogue(document)
        for rows in ([], None, (), [{'model': 1, 'price': 1}]*16385,
                     [{'model': 1, 'price': 1}, {'model': 1, 'price': 2}]):
            with self.subTest(rows=str(rows)[:100]), self.assertRaises(ValueError):
                validate_rows(rows)
        for field, values in {'model': (0, -1, 1000001, True, 1.0, '1'),
                              'price': (0, -1, 1000000000, True, 1.0, '1')}.items():
            for value in values:
                row = {'model': 1, 'price': 1};row[field] = value
                with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                    validate_rows([row])
        for row in ({'model': 1}, {'model': 1, 'price': 1, 'enabled': True}, [1, 1]):
            with self.assertRaises(ValueError):validate_rows([row])
        self.assertEqual(validate_rows([{'model': 1000000, 'price': 999999999}])[0]['model'], 1000000)
        value = validate_catalogue(self.document);value['models'][0]['price'] = 1
        self.assertEqual(self.document['models'][0]['price'], 20000)

    def test_local_parser_rejects_duplicate_json_nonfinite_and_oversize(self):
        file = self.root/'manifest.json'
        for text in ('{"schema":1,"schema":1}', '{"models":[{"model":1,"model":2,"price":1}]}',
                     '{"schema":NaN}', '{"schema":Infinity}', '[]', '{'):
            file.write_text(text)
            with self.subTest(text=text), self.assertRaises(ValueError):load_catalogue(file)
        file.write_bytes(b'x'*(MAX_MANIFEST_BYTES+1))
        with self.assertRaisesRegex(ValueError, 'too large'):load_catalogue(file)
        file.write_bytes(b'\xff')
        with self.assertRaises(ValueError):load_catalogue(file)

    def test_bulk_preserves_admin_and_account_state_and_is_idempotent(self):
        store = EconomyStore(self.root/'profiles.sqlite3')
        store.set_catalog(ROOM, 1064, 77, False);store.set_catalog(ROOM, 1064, 88, False)
        account = store.load(ROOM, PLAYER)
        before = None
        with store.connect() as db:
            before = db.execute('SELECT * FROM economy_catalog WHERE room=?', (ROOM,)).fetchall()
        rows = [{'model': 1064, 'price': 20000}, {'model': 342, 'price': 25000}]
        self.assertEqual(store.import_catalog(ROOM, rows), {'inserted': 1, 'preserved': 1})
        self.assertEqual(store.import_catalog(ROOM, rows), {'inserted': 0, 'preserved': 2})
        self.assertEqual(store.load(ROOM, PLAYER), account)
        with store.connect() as db:
            self.assertEqual(db.execute('SELECT * FROM economy_catalog WHERE room=? AND model=1064', (ROOM,)).fetchall(), before)
            self.assertEqual(db.execute('SELECT price,version,enabled FROM economy_catalog WHERE room=? AND model=342', (ROOM,)).fetchone(), (25000, 1, 1))
            self.assertEqual(db.execute('SELECT COUNT(*) FROM economy_accounts').fetchone()[0], 1)
        self.assertEqual(store.catalog('33'*32), [])

    def test_invalid_batch_is_rejected_before_write_and_sql_failure_rolls_back(self):
        store = EconomyStore(self.root/'profiles.sqlite3')
        with patch.object(store, 'connect', side_effect=AssertionError('write opened')):
            for rows in ([], [{'model': 1, 'price': 1}, {'model': 2, 'price': False}],
                         [{'model': 1, 'price': 1}, {'model': 1, 'price': 2}]):
                with self.assertRaises(ValueError):store.import_catalog(ROOM, rows)
        with store.connect(write=True) as db:
            db.execute("CREATE TRIGGER fixture_reject BEFORE INSERT ON economy_catalog WHEN NEW.model=2 BEGIN SELECT RAISE(ABORT,'fixture'); END")
        with self.assertRaises(sqlite3.IntegrityError):
            store.import_catalog(ROOM, [{'model': 1, 'price': 1}, {'model': 2, 'price': 2}])
        self.assertEqual(store.catalog(ROOM), [])

    def config(self):
        (self.root/'players.example.json').write_text(json.dumps({'schema': 1, 'players': [
            {'identity': '44'*16, 'key_env': 'AUTOSHOW_TEST_KEY', 'enabled': True}]}))
        path = self.root/'server.ini'
        path.write_text((ROOT/'server/server.auth.example.ini').read_text())
        return path

    def test_default_manual_and_invalid_configuration(self):
        path = self.config()
        with patch.dict(os.environ, AUTOSHOW_TEST_KEY='55'*32):
            self.assertEqual(load_config(path).catalogue, 'autoshow')
            path.write_text(path.read_text().replace('catalogue=autoshow', ''))
            self.assertEqual(load_config(path).catalogue, 'autoshow')
            path.write_text(path.read_text().replace('[economy]', '[economy]\ncatalogue=manual'))
            self.assertEqual(load_config(path).catalogue, 'manual')
            path.write_text(path.read_text().replace('catalogue=manual', 'catalogue=client'))
            with self.assertRaises(ConfigError):load_config(path)

    def test_authrelay_fresh_boot_seeds_once_and_manual_stays_empty(self):
        path = self.config()
        with patch.dict(os.environ, AUTOSHOW_TEST_KEY='55'*32):
            config = load_config(path)
            relay = AuthRelay(config);relay.open_accounts()
            self.assertEqual(len(relay.account_store.catalog(relay.account_namespace)), 498)
            with relay.account_store.connect() as db:
                self.assertEqual(db.execute('SELECT COUNT(*) FROM economy_accounts').fetchone()[0], 0)
            relay.account_store.set_catalog(relay.account_namespace, 1064, 123, False)
            other = AuthRelay(config);other.open_accounts()
            with other.account_store.connect() as db:
                self.assertEqual(db.execute('SELECT price,version,enabled FROM economy_catalog WHERE room=? AND model=1064', (other.account_namespace,)).fetchone(), (123, 2, 0))
            manual = AuthRelay(replace(config, catalogue='manual', state_directory=self.root/'manual'))
            manual.open_accounts();self.assertEqual(manual.account_store.catalog(manual.account_namespace), [])

    def test_local_admin_imports_manifest_and_invalid_input_creates_no_database(self):
        manifest = self.root/'manifest.json';manifest.write_text(json.dumps(self.document))
        config = self.root/'room.json';config.write_text(json.dumps({'room': '33'*16}))
        database = self.root/'admin.sqlite3'
        command = [sys.executable, str(ROOT/'tools/economy_admin.py'), '--config', str(config),
                   '--db', str(database), 'import-autoshow', str(manifest)]
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)['inserted'], 1)
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)['preserved'], 1)
        manifest.write_text(json.dumps({**self.document, 'models': []}))
        absent = self.root/'must-not-exist.sqlite3';command[command.index(str(database))] = str(absent)
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(absent.exists())

    def test_authrelay_refuses_manifest_for_another_game_build(self):
        path = self.config()
        with patch.dict(os.environ, AUTOSHOW_TEST_KEY='55'*32):
            relay = AuthRelay(load_config(path))
            with patch('server.auth.load_catalogue', return_value={**self.document, 'game_sha256': '00'*32}):
                with self.assertRaisesRegex(ValueError, 'supported game build'):relay.open_accounts()
            self.assertIsNone(relay.account_store)
            with sqlite3.connect(relay.config.state_directory/'profiles.sqlite3') as db:
                self.assertEqual(db.execute('SELECT COUNT(*) FROM economy_catalog').fetchone()[0], 0)

    def test_packages_include_trusted_manifest_and_service(self):
        paths = ['server/services/catalogue.py', 'server/data/autoshow-b8c18ec8.json']
        archives = [package(self.root/'server.zip'), io.BytesIO(release_bytes('0.1.0-autoshow'))]
        for source in archives:
            with zipfile.ZipFile(source) as archive:
                for name in paths:
                    self.assertEqual(archive.read(name), (ROOT/name).read_bytes())
                self.assertEqual(len(json.loads(archive.read(paths[1]))['models']), 498)
                self.assertFalse(any(name.endswith(('.sqlite3', '.pem', '.log')) for name in archive.namelist()))


if __name__ == '__main__':
    unittest.main()
