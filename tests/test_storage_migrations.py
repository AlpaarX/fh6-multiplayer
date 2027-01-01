"""Preserve prior database contents while adopting numbered component schemas."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
import hashlib
import json
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from server.services import migrations
from server.services.profiles import ProfileStore, DEFAULT_CONFIG, DEFAULT_DATABASE
from server.services.economy import EconomyStore
from release.sqlite_backup import copy_database

ROOT = Path(__file__).resolve().parents[1]
# Frozen schema shipped before component migration metadata was introduced.
LEGACY = '''
CREATE TABLE profiles(room TEXT NOT NULL, player TEXT NOT NULL, revision INTEGER NOT NULL,
 snapshot BLOB NOT NULL, updated TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP, PRIMARY KEY(room, player));
CREATE TABLE economy_accounts(room TEXT NOT NULL, player TEXT NOT NULL,
 revision INTEGER NOT NULL DEFAULT 0 CHECK(revision >= 0),
 credits INTEGER NOT NULL DEFAULT 0 CHECK(credits BETWEEN 0 AND 999999999),
 xp INTEGER NOT NULL DEFAULT 0 CHECK(xp BETWEEN 0 AND 2147483647),PRIMARY KEY(room,player));
CREATE TABLE economy_catalog(room TEXT NOT NULL,model INTEGER NOT NULL,
 price INTEGER NOT NULL CHECK(price BETWEEN 1 AND 999999999),version INTEGER NOT NULL CHECK(version > 0),
 enabled INTEGER NOT NULL CHECK(enabled IN (0,1)),PRIMARY KEY(room,model));
CREATE TABLE economy_rewards(room TEXT NOT NULL,reward TEXT NOT NULL,player TEXT NOT NULL,
 credits INTEGER NOT NULL,xp INTEGER NOT NULL,model INTEGER,
 claimed INTEGER NOT NULL DEFAULT 0 CHECK(claimed IN (0,1)),PRIMARY KEY(room,reward));
CREATE TABLE economy_cars(room TEXT NOT NULL,player TEXT NOT NULL,car TEXT NOT NULL,
 model INTEGER NOT NULL,source TEXT NOT NULL,PRIMARY KEY(room,player,car),
 FOREIGN KEY(room,player) REFERENCES economy_accounts(room,player));
CREATE TABLE economy_ledger(room TEXT NOT NULL,player TEXT NOT NULL,request TEXT NOT NULL,
 fingerprint TEXT NOT NULL,operation TEXT NOT NULL,credits_delta INTEGER NOT NULL,xp_delta INTEGER NOT NULL,
 response TEXT NOT NULL,created TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,PRIMARY KEY(room,player,request),
 FOREIGN KEY(room,player) REFERENCES economy_accounts(room,player));
'''


def canonical(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':'))


class StorageMigrationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='fh6-storage-migration-')
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name)/'profiles.sqlite3'
        self.room, self.player = '1'*64, '2'*64
        self.request, self.reward, self.car = 'd'*32, 'a'*32, 'b'*32
        self.snapshot = b'FH6SAVE1\0\0\0\0'
        self.body = {'request':self.request, 'revision':0, 'reward':self.reward}
        self.receipt = {'revision':1,'credits':100,'xp':5,'cars':[{'id':self.car,'model':1215}]}

    def legacy(self):
        with closing(sqlite3.connect(self.path)) as db, db:
            db.executescript(LEGACY)
            db.execute('INSERT INTO profiles VALUES(?,?,?,?,?)',(self.room,self.player,7,self.snapshot,'2026-01-01'))
            db.execute('INSERT INTO economy_accounts VALUES(?,?,?,?,?)',(self.room,self.player,1,100,5))
            db.execute('INSERT INTO economy_catalog VALUES(?,?,?,?,?)',(self.room,1215,25,3,1))
            db.execute('INSERT INTO economy_rewards VALUES(?,?,?,?,?,?,?)',(self.room,self.reward,self.player,100,5,1215,1))
            db.execute('INSERT INTO economy_cars VALUES(?,?,?,?,?)',(self.room,self.player,self.car,1215,self.request))
            fingerprint=hashlib.sha256(canonical({'operation':'claim',**self.body}).encode()).hexdigest()
            db.execute('INSERT INTO economy_ledger VALUES(?,?,?,?,?,?,?,?,?)',
                       (self.room,self.player,self.request,fingerprint,'claim',100,5,canonical(self.receipt),'2026-01-01'))

    def rows(self):
        with closing(sqlite3.connect(self.path)) as db, db:
            return {name:list(db.execute('SELECT * FROM '+name+' ORDER BY 1,2'))
                    for name in ('profiles','economy_accounts','economy_catalog','economy_rewards','economy_cars','economy_ledger')}

    def dump(self):
        with closing(sqlite3.connect(self.path)) as db, db:
            return '\n'.join(db.iterdump())

    def test_exact_legacy_data_and_receipt_adopt_without_replacement(self):
        self.legacy();before=self.rows()
        profile=ProfileStore(self.path);economy=EconomyStore(self.path)
        self.assertEqual(self.rows(),before)
        self.assertEqual(profile.load(self.room,self.player),(7,self.snapshot))
        self.assertEqual(economy.transact(self.room,self.player,'claim',self.body),self.receipt)
        self.assertEqual(self.rows(),before)
        with closing(sqlite3.connect(self.path)) as db, db:
            self.assertEqual(dict(db.execute('SELECT component,version FROM fh6_schema_versions')),
                             {'profiles':1,'economy':1})
        ProfileStore(self.path);EconomyStore(self.path)
        self.assertEqual(self.rows(),before)

    def test_malformed_unversioned_schema_is_refused_without_changes(self):
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute('CREATE TABLE economy_accounts(room TEXT,player TEXT,credits INTEGER)')
            db.execute("INSERT INTO economy_accounts VALUES('keep','me',123)")
        before=self.dump()
        with self.assertRaises(migrations.SchemaError):EconomyStore(self.path)
        self.assertEqual(self.dump(),before)

    def test_identifier_token_boundaries_cannot_masquerade_as_known_schema(self):
        # Removing SQL whitespace must not confuse a column named snapshotBLOB
        # with the separate snapshot column and its BLOB type.
        malformed=LEGACY.split(';',1)[0].replace('snapshot BLOB','snapshotBLOB')
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute(malformed)
        before=self.dump()
        with self.assertRaises(migrations.SchemaError):ProfileStore(self.path)
        self.assertEqual(self.dump(),before)

    def test_view_or_case_alias_cannot_replace_managed_table(self):
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute('CREATE VIEW PROFILES AS SELECT 1 AS room')
        before=self.dump()
        with self.assertRaises(migrations.SchemaError):ProfileStore(self.path)
        self.assertEqual(self.dump(),before)

    def test_future_or_unknown_component_metadata_refuses_all_writes(self):
        self.legacy();ProfileStore(self.path);EconomyStore(self.path)
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute("UPDATE fh6_schema_versions SET version=2 WHERE component='economy'")
        before=self.dump()
        for store in (ProfileStore,EconomyStore):
            with self.assertRaises(migrations.SchemaError):store(self.path)
            self.assertEqual(self.dump(),before)
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute("UPDATE fh6_schema_versions SET version=1 WHERE component='economy'")
            db.execute("INSERT INTO fh6_schema_versions VALUES('future_component',1)")
        before=self.dump()
        with self.assertRaises(migrations.SchemaError):ProfileStore(self.path)
        self.assertEqual(self.dump(),before)

    def test_legacy_cli_reports_future_database_before_binding(self):
        self.legacy();ProfileStore(self.path);EconomyStore(self.path)
        with closing(sqlite3.connect(self.path)) as db, db:
            db.execute("UPDATE fh6_schema_versions SET version=2 WHERE component='economy'")
        config=Path(self.temp.name)/'room.json'
        config.write_text(json.dumps({'room':'1'*32}))
        before=self.dump()
        completed=subprocess.run([sys.executable,str(ROOT/'tools/profile_server.py'),
                                  '--config',str(config),'--db',str(self.path)],
                                 cwd=ROOT,capture_output=True,text=True)
        self.assertEqual(completed.returncode,2)
        self.assertIn('storage is incompatible or unavailable',completed.stderr)
        self.assertNotIn('Traceback',completed.stderr)
        self.assertNotIn('1'*32,completed.stdout+completed.stderr)
        self.assertEqual(self.dump(),before)

    def test_versioned_missing_tables_and_malformed_metadata_are_not_recreated(self):
        self.legacy();ProfileStore(self.path);EconomyStore(self.path)
        with closing(sqlite3.connect(self.path)) as db, db:db.execute('DROP TABLE economy_catalog')
        before=self.dump()
        with self.assertRaises(migrations.SchemaError):EconomyStore(self.path)
        self.assertEqual(self.dump(),before)
        other=Path(self.temp.name)/'other.sqlite3'
        with closing(sqlite3.connect(other)) as db, db:db.execute('CREATE TABLE fh6_schema_versions(component TEXT,version TEXT)')
        with self.assertRaises(migrations.SchemaError):ProfileStore(other)

    def test_migration_failure_rolls_back_schema_and_version_together(self):
        self.legacy();before=self.dump()
        broken=migrations.SCHEMAS['economy']+('CREATE TABLE invalid(',)
        with patch.dict(migrations.SCHEMAS,{'economy':broken}), self.assertRaises(sqlite3.DatabaseError):
            EconomyStore(self.path)
        self.assertEqual(self.dump(),before)
        with closing(sqlite3.connect(self.path)) as db, db:
            self.assertIsNone(db.execute("SELECT name FROM sqlite_master WHERE name='fh6_schema_versions'").fetchone())

    def test_concurrent_component_initializers_serialize(self):
        def initialize(index):
            (ProfileStore if index%2 else EconomyStore)(self.path)
        with ThreadPoolExecutor(max_workers=6) as pool:
            list(pool.map(initialize,range(12)))
        with closing(sqlite3.connect(self.path)) as db, db:
            self.assertEqual(dict(db.execute('SELECT component,version FROM fh6_schema_versions')),
                             {'profiles':1,'economy':1})

    def test_backup_restore_keeps_versions_and_existing_data(self):
        self.legacy();ProfileStore(self.path);EconomyStore(self.path);before=self.rows()
        backup=Path(self.temp.name)/'backup.sqlite3';restored=Path(self.temp.name)/'restored.sqlite3'
        copy_database(self.path,backup);copy_database(backup,restored)
        self.assertEqual(ProfileStore(restored).load(self.room,self.player),(7,self.snapshot))
        self.assertEqual(EconomyStore(restored).transact(self.room,self.player,'claim',self.body),self.receipt)
        with closing(sqlite3.connect(restored)) as db, db:
            self.assertEqual(dict(db.execute('SELECT component,version FROM fh6_schema_versions')),
                             {'profiles':1,'economy':1})
        self.assertEqual(self.rows(),before)

    def test_compatibility_imports_cli_and_default_paths(self):
        sys.path.insert(0,str(ROOT/'tools'))
        import profile_server,economy_store
        self.assertIs(profile_server.ProfileStore,ProfileStore)
        self.assertIs(economy_store.EconomyStore,EconomyStore)
        self.assertEqual(DEFAULT_CONFIG,ROOT/'lan-room.json')
        self.assertEqual(DEFAULT_DATABASE,ROOT/'launcher-state/profiles.sqlite3')
        for command in ([sys.executable,str(ROOT/'tools/profile_server.py'),'--help'],
                        [sys.executable,'-m','server.services.profiles','--help']):
            completed=subprocess.run(command,cwd=ROOT,capture_output=True,text=True,check=True)
            self.assertIn('--authoritative-economy',completed.stdout)
        self.assertFalse((Path(self.temp.name)/'launcher-state').exists())


if __name__=='__main__':unittest.main()
