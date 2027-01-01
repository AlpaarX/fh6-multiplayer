"""Rehearse storage migration and rollback in a new directory; never deploy."""
import argparse
from contextlib import closing
import hashlib
import json
import os
from pathlib import Path
import sqlite3
import struct

from .sqlite_backup import copy_database
from server.services import migrations


def logical_state(path):
    """Internal, order-independent row fingerprints; never export player values."""
    with closing(sqlite3.connect(Path(path).resolve().as_uri() + '?mode=ro', uri=True)) as db:
        if db.execute('PRAGMA integrity_check').fetchone() != ('ok',):
            raise ValueError('SQLite integrity check failed')
        # Include SQLite-owned tables too: sqlite_sequence affects future IDs.
        schema = tuple(db.execute("SELECT type,name,tbl_name,sql FROM sqlite_master ORDER BY type,name"))
        tables = {}
        for kind, name, _, _ in schema:
            if kind != 'table':
                continue
            quoted = '"' + name.replace('"', '""') + '"'
            rows = []
            for row in db.execute('SELECT * FROM ' + quoted):
                digest = hashlib.sha256()
                for value in row:
                    if value is None:
                        tag, data = b'n', b''
                    elif isinstance(value, bytes):
                        tag, data = b'b', value
                    elif isinstance(value, str):
                        tag, data = b's', value.encode('utf-8')
                    elif isinstance(value, int):
                        tag, data = b'i', str(value).encode('ascii')
                    else:
                        tag, data = b'f', struct.pack('!d', value)
                    digest.update(tag + len(data).to_bytes(8, 'big') + data)
                rows.append(digest.digest())
            tables[name] = (len(rows), hashlib.sha256(b''.join(sorted(rows))).hexdigest())
        return schema, tables


def rehearse(source, destination, components):
    source, destination = Path(source), Path(destination)
    components = tuple(components)
    if not components or len(set(components)) != len(components) or any(c not in migrations.CURRENT for c in components):
        raise ValueError('Select each supported component once')
    if source.is_symlink() or not source.is_file():
        raise ValueError('Source must be an explicit ordinary SQLite file')
    # mkdir is exclusive: existing rehearsal evidence can never be overwritten.
    os.mkdir(destination, mode=0o700)
    backup = copy_database(source, destination/'backup.sqlite3')
    baseline = logical_state(backup)
    candidate = copy_database(backup, destination/'candidate.sqlite3')
    report = dict(schema=1, status='pass', components=list(components),
                  target_versions={c: migrations.CURRENT[c] for c in components},
                  backup_sha256=hashlib.sha256(backup.read_bytes()).hexdigest(),
                  migration='not-run', existing_rows_preserved=False,
                  rollback='not-run', deployment='not-performed')
    try:
        for component in components:
            migrations.initialize(candidate, component)
        _, after = logical_state(candidate)
        for name, fingerprint in baseline[1].items():
            if name != migrations.VERSION_TABLE and after.get(name) != fingerprint:
                raise ValueError('Existing data changed during migration')
        report.update(migration='pass', existing_rows_preserved=True)
    except (sqlite3.Error, ValueError):
        # Deliberately omit SQL, table names, paths and exception text from reports.
        report.update(status='refused', migration='refused')
    restored = copy_database(backup, destination/'rollback.sqlite3')
    if logical_state(restored) != baseline:
        raise ValueError('Restored database differs from backup')
    if hashlib.sha256(backup.read_bytes()).hexdigest() != report['backup_sha256']:
        raise ValueError('Backup changed during rehearsal')
    report['rollback'] = 'pass'
    with (destination/'report.json').open('x', encoding='utf-8') as stream:
        json.dump(report, stream, indent=2, sort_keys=True)
        stream.write('\n')
    os.chmod(destination/'report.json', 0o600)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path, help='new private rehearsal directory; parent must exist')
    parser.add_argument('--component', action='append', choices=tuple(migrations.CURRENT), required=True)
    args = parser.parse_args()
    try:
        report = rehearse(args.source, args.destination, args.component)
    except (OSError, ValueError, sqlite3.Error):
        parser.exit(2, 'Rehearsal could not complete; use an ordinary SQLite source and a new writable directory.\n'
                       'Existing data was not replaced; retain any partial rehearsal directory for review.\n')
    print(json.dumps(report, sort_keys=True))
    return 0 if report['status'] == 'pass' else 1


if __name__ == '__main__':
    raise SystemExit(main())
