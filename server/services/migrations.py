"""Atomic component migrations for current profile/economy storage.

Version 1 creates fresh tables or adopts the exact previously shipped unversioned
schema. No snapshot, balance, receipt, or user table is dropped/replaced.
"""
import re
import sqlite3
import time
from contextlib import closing


class SchemaError(sqlite3.DatabaseError):
    pass


def enable_wal(db, timeout=15):
    """WAL mode changes can return BUSY without running SQLite's busy handler."""
    deadline = time.monotonic() + timeout
    while True:
        try:
            db.execute('PRAGMA journal_mode=WAL')
            return
        except sqlite3.OperationalError as error:
            code = getattr(error, 'sqlite_errorcode', 0) & 0xff
            if code not in (sqlite3.SQLITE_BUSY, sqlite3.SQLITE_LOCKED) or time.monotonic() >= deadline:
                raise
            time.sleep(0.01)


VERSION_TABLE = 'fh6_schema_versions'
VERSION_SQL = "CREATE TABLE IF NOT EXISTS fh6_schema_versions (component TEXT NOT NULL PRIMARY KEY, version INTEGER NOT NULL CHECK(version >= 0))"
CURRENT = {'profiles': 1, 'economy': 1, 'economy_paint': 1}

SCHEMAS = {
    'profiles': (
        """CREATE TABLE IF NOT EXISTS profiles (
            room TEXT NOT NULL, player TEXT NOT NULL, revision INTEGER NOT NULL,
            snapshot BLOB NOT NULL, updated TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
            PRIMARY KEY(room, player))""",
    ),
    'economy': (
        """CREATE TABLE IF NOT EXISTS economy_accounts (
            room TEXT NOT NULL, player TEXT NOT NULL,
            revision INTEGER NOT NULL DEFAULT 0 CHECK(revision >= 0),
            credits INTEGER NOT NULL DEFAULT 0 CHECK(credits BETWEEN 0 AND 999999999),
            xp INTEGER NOT NULL DEFAULT 0 CHECK(xp BETWEEN 0 AND 2147483647),
            PRIMARY KEY(room,player))""",
        """CREATE TABLE IF NOT EXISTS economy_catalog (
            room TEXT NOT NULL, model INTEGER NOT NULL,
            price INTEGER NOT NULL CHECK(price BETWEEN 1 AND 999999999),
            version INTEGER NOT NULL CHECK(version > 0),
            enabled INTEGER NOT NULL CHECK(enabled IN (0,1)),
            PRIMARY KEY(room,model))""",
        """CREATE TABLE IF NOT EXISTS economy_rewards (
            room TEXT NOT NULL, reward TEXT NOT NULL, player TEXT NOT NULL,
            credits INTEGER NOT NULL, xp INTEGER NOT NULL, model INTEGER,
            claimed INTEGER NOT NULL DEFAULT 0 CHECK(claimed IN (0,1)),
            PRIMARY KEY(room,reward))""",
        """CREATE TABLE IF NOT EXISTS economy_cars (
            room TEXT NOT NULL, player TEXT NOT NULL, car TEXT NOT NULL,
            model INTEGER NOT NULL, source TEXT NOT NULL,
            PRIMARY KEY(room,player,car),
            FOREIGN KEY(room,player) REFERENCES economy_accounts(room,player))""",
        """CREATE TABLE IF NOT EXISTS economy_ledger (
            room TEXT NOT NULL, player TEXT NOT NULL, request TEXT NOT NULL,
            fingerprint TEXT NOT NULL, operation TEXT NOT NULL,
            credits_delta INTEGER NOT NULL, xp_delta INTEGER NOT NULL,
            response TEXT NOT NULL, created TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
            PRIMARY KEY(room,player,request),
            FOREIGN KEY(room,player) REFERENCES economy_accounts(room,player))""",
    ),
    'economy_paint': (
        """CREATE TABLE IF NOT EXISTS economy_car_paint (
            room TEXT NOT NULL, player TEXT NOT NULL, car TEXT NOT NULL,
            kind INTEGER NOT NULL CHECK(kind IN (0,1)),
            paint_index INTEGER NOT NULL CHECK(paint_index BETWEEN 0 AND 65535),
            CHECK(kind != 0 OR paint_index = 0),
            PRIMARY KEY(room,player,car),
            FOREIGN KEY(room,player,car) REFERENCES economy_cars(room,player,car) ON DELETE CASCADE)""",
    ),
}


def normalized(statement):
    statement = re.sub(r'\bIF\s+NOT\s+EXISTS\b', '', statement, flags=re.IGNORECASE)
    tokens = re.findall(r"'(?:''|[^'])*'|\"(?:\"\"|[^\"])*\"|[A-Za-z_][A-Za-z_0-9]*|[0-9]+|>=|<=|<>|!=|[^\s]", statement)
    if tokens and tokens[-1] == ';':
        tokens.pop()
    return tuple(token if token.startswith(("'", '\"')) else token.casefold() for token in tokens)


def table_name(statement):
    return re.search(r'CREATE TABLE IF NOT EXISTS ([a-z_]+)', statement).group(1)


EXPECTED = {table_name(statement): statement
            for statements in SCHEMAS.values() for statement in statements}
TABLES = {component: tuple(table_name(statement) for statement in statements)
          for component, statements in SCHEMAS.items()}


def initialize(path, component):
    """Serialize validation and version-1 creation/adoption in one transaction.

    Refuse future/unknown metadata or changed known schemas before changing any
    tables. SQLite rollback covers DDL and version rows together. Store callers
    select WAL only after this compatibility gate succeeds.
    """
    if component not in CURRENT:
        raise SchemaError('Unknown storage component')
    with closing(sqlite3.connect(str(path), timeout=15, isolation_level=None)) as db:
        db.execute('PRAGMA foreign_keys=ON')
        db.execute('BEGIN IMMEDIATE')
        try:
            objects = {name.casefold(): (kind, statement)
                       for name, kind, statement in db.execute('SELECT name,type,sql FROM sqlite_master')}
            for name in (*EXPECTED, VERSION_TABLE):
                if name in objects and (objects[name][0] != 'table' or not isinstance(objects[name][1], str)):
                    raise SchemaError('Unsupported storage object: ' + name)
            present = {name: statement for name, (kind, statement) in objects.items() if kind == 'table'}
            versions = {}
            if VERSION_TABLE in present:
                if normalized(present[VERSION_TABLE]) != normalized(VERSION_SQL):
                    raise SchemaError('Unsupported storage version table')
                for name, version in db.execute('SELECT component,version FROM fh6_schema_versions'):
                    if name not in CURRENT or type(version) is not int or not 0 <= version <= CURRENT[name]:
                        raise SchemaError('Unsupported storage component version')
                    versions[name] = version
            for name, statement in EXPECTED.items():
                if name in present and normalized(present[name]) != normalized(statement):
                    raise SchemaError('Unsupported storage table: ' + name)
            for name, version in versions.items():
                if version and any(table not in present for table in TABLES[name]):
                    raise SchemaError('Versioned storage tables are incomplete')
            db.execute(VERSION_SQL)
            # Migration 1 is deliberately data-preserving: create or adopt only.
            if versions.get(component, 0) < 1:
                for statement in SCHEMAS[component]:
                    db.execute(statement)
                db.execute('INSERT INTO fh6_schema_versions(component,version) VALUES(?,1) '
                           'ON CONFLICT(component) DO UPDATE SET version=excluded.version', (component,))
            db.commit()
        except BaseException:
            db.rollback()
            raise
