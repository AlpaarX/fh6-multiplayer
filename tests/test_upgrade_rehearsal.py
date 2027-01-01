"""Exercise real backup/migration/rollback without an installed player database."""
from contextlib import closing
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from release.upgrade_rehearsal import logical_state, rehearse
from server.services import migrations
from server.services.economy import EconomyStore


class UpgradeRehearsalTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.source = self.root/'source.sqlite3'
        self.output = self.root/'review'

    def legacy(self):
        with closing(sqlite3.connect(self.source)) as db, db:
            db.execute('CREATE TABLE profiles(room TEXT NOT NULL, player TEXT NOT NULL, '
                       'revision INTEGER NOT NULL, snapshot BLOB NOT NULL, '
                       'updated TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP, PRIMARY KEY(room,player))')
            db.execute('INSERT INTO profiles VALUES(?,?,?,?,?)', ('private-room', 'private-player', 7,
                       b'private-snapshot\x00\xff', '2026-01-01'))
            db.execute('CREATE TABLE custom_progress(key TEXT,value BLOB)')
            db.executemany('INSERT INTO custom_progress VALUES(?,?)', [('duplicate', b'keep')]*2)

    def test_legacy_profiles_and_economy_preserve_rows_and_rollback(self):
        self.legacy()
        EconomyStore(self.source)
        with closing(sqlite3.connect(self.source)) as db, db:
            db.execute('INSERT INTO economy_accounts VALUES(?,?,?,?,?)', ('r', 'p', 5, 123, 7))
            db.execute('DROP TABLE fh6_schema_versions')
        before = logical_state(self.source)
        source_bytes = self.source.read_bytes()
        result = rehearse(self.source, self.output, ['profiles', 'economy'])
        self.assertEqual(result['status'], 'pass')
        self.assertTrue(result['existing_rows_preserved'])
        self.assertEqual(result['rollback'], 'pass')
        self.assertEqual(logical_state(self.output/'rollback.sqlite3'), before)
        self.assertEqual(self.source.read_bytes(), source_bytes)
        with closing(sqlite3.connect(self.output/'candidate.sqlite3')) as db:
            self.assertEqual(dict(db.execute('SELECT * FROM fh6_schema_versions')), {'profiles': 1, 'economy': 1})
            self.assertEqual(db.execute('SELECT credits FROM economy_accounts').fetchone(), (123,))
        encoded = json.dumps(result)
        for secret in ('private-room', 'private-player', 'private-snapshot', str(self.source)):
            self.assertNotIn(secret, encoded)
        self.assertEqual(result, json.loads((self.output/'report.json').read_text()))
        if os.name == 'posix':
            self.assertEqual(self.output.stat().st_mode & 0o777, 0o700)
            for name in ('backup.sqlite3', 'candidate.sqlite3', 'rollback.sqlite3', 'report.json'):
                self.assertEqual((self.output/name).stat().st_mode & 0o777, 0o600)

    def test_committed_wal_included_while_original_writer_remains_open(self):
        self.legacy()
        with closing(sqlite3.connect(self.source)) as writer:
            writer.execute('PRAGMA journal_mode=WAL')
            writer.execute('UPDATE profiles SET revision=42')
            writer.commit()
            self.assertEqual(rehearse(self.source, self.output, ['profiles'])['status'], 'pass')
            with closing(sqlite3.connect(self.output/'rollback.sqlite3')) as restored:
                self.assertEqual(restored.execute('SELECT revision FROM profiles').fetchone(), (42,))
            self.assertNotIn(migrations.VERSION_TABLE, dict(writer.execute("SELECT name,sql FROM sqlite_master")))

    def test_autoincrement_sequence_and_empty_tables_survive_restore(self):
        self.legacy()
        with closing(sqlite3.connect(self.source)) as db, db:
            db.execute('CREATE TABLE events(id INTEGER PRIMARY KEY AUTOINCREMENT,payload TEXT)')
            db.execute("INSERT INTO events(id,payload) VALUES(100,'keep-sequence')")
            db.execute('DELETE FROM events')
        self.assertEqual(rehearse(self.source, self.output, ['profiles'])['status'], 'pass')
        for name in ('candidate.sqlite3', 'rollback.sqlite3'):
            with closing(sqlite3.connect(self.output/name)) as db, db:
                db.execute("INSERT INTO events(payload) VALUES('next')")
                self.assertEqual(db.execute('SELECT id FROM events').fetchone(), (101,))

    def test_future_schema_refused_and_original_backup_restores(self):
        self.legacy()
        migrations.initialize(self.source, 'profiles')
        with closing(sqlite3.connect(self.source)) as db, db:
            db.execute('UPDATE fh6_schema_versions SET version=99')
        before = logical_state(self.source)
        result = rehearse(self.source, self.output, ['profiles'])
        self.assertEqual((result['status'], result['migration'], result['rollback']), ('refused', 'refused', 'pass'))
        self.assertEqual(logical_state(self.source), before)
        self.assertEqual(logical_state(self.output/'rollback.sqlite3'), before)
        self.assertEqual(logical_state(self.output/'candidate.sqlite3'), before)

    def test_failure_inside_migration_rolls_back_ddl_and_versions(self):
        self.legacy()
        before = logical_state(self.source)
        with patch.dict(migrations.SCHEMAS, {'economy': (*migrations.SCHEMAS['economy'], 'INVALID SQL')}):
            result = rehearse(self.source, self.output, ['economy'])
        self.assertEqual(result['status'], 'refused')
        self.assertEqual(logical_state(self.output/'candidate.sqlite3'), before)
        self.assertEqual(logical_state(self.output/'rollback.sqlite3'), before)

    def test_existing_outputs_and_source_alias_cannot_be_overwritten(self):
        self.legacy()
        self.output.mkdir()
        marker = self.output/'keep'; marker.write_text('previous evidence')
        with self.assertRaises(FileExistsError):
            rehearse(self.source, self.output, ['profiles'])
        self.assertEqual(marker.read_text(), 'previous evidence')
        linked = self.root/'linked'; linked.symlink_to(self.source)
        with self.assertRaises(ValueError):
            rehearse(linked, self.root/'other', ['profiles'])
        self.assertFalse((self.root/'other').exists())
        for components in ([], ['profiles', 'profiles'], ['unknown']):
            with self.assertRaises(ValueError):
                rehearse(self.source, self.root/'invalid', components)
        self.assertFalse((self.root/'invalid').exists())

    def test_row_mutation_is_refused_even_when_sqlite_integrity_passes(self):
        self.legacy()
        initialize = migrations.initialize
        def corrupt(path, component):
            initialize(path, component)
            with closing(sqlite3.connect(path)) as db, db:
                db.execute('UPDATE profiles SET revision=0')
        with patch.object(migrations, 'initialize', side_effect=corrupt):
            result = rehearse(self.source, self.output, ['profiles'])
        self.assertEqual(result['status'], 'refused')
        self.assertFalse(result['existing_rows_preserved'])
        self.assertEqual(logical_state(self.output/'rollback.sqlite3'), logical_state(self.source))

    def test_cli_refusal_is_bounded_and_has_no_traceback_or_private_values(self):
        self.legacy()
        with closing(sqlite3.connect(self.source)) as db, db:
            db.execute('ALTER TABLE profiles ADD COLUMN private_unknown TEXT')
        command = [sys.executable, '-m', 'release.upgrade_rehearsal', str(self.source),
                   str(self.output), '--component', 'profiles']
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(json.loads(result.stdout)['status'], 'refused')
        self.assertEqual(result.stderr, '')
        second = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(second.returncode, 2)
        self.assertNotIn('Traceback', second.stderr)
        self.assertNotIn(str(self.source), second.stderr)


if __name__ == '__main__':
    unittest.main()
