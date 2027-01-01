"""Consistent SQLite backup or restore into a NEW path; never overwrite a database."""
import argparse
from contextlib import closing
import os
from pathlib import Path
import sqlite3


def copy_database(source, destination):
    source, destination = Path(source).resolve(), Path(destination).resolve()
    if not source.is_file():
        raise ValueError('source: existing SQLite database required')
    if source == destination or any(Path(str(destination) + suffix).exists()
                                    for suffix in ('', '-wal', '-shm', '-journal')):
        raise ValueError('destination: use a new path with no database or sidecars')
    # mode=ro refuses accidental creation and includes committed WAL transactions.
    with closing(sqlite3.connect(source.as_uri() + '?mode=ro', uri=True, timeout=10)) as original:
        if original.execute('PRAGMA quick_check').fetchone() != ('ok',):
            raise ValueError('source: SQLite integrity check failed')
        fd = os.open(destination, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        os.close(fd)
        try:
            with closing(sqlite3.connect(destination)) as copy:
                original.backup(copy, pages=256, sleep=.05)
                if copy.execute('PRAGMA integrity_check').fetchone() != ('ok',):
                    raise ValueError('destination: SQLite integrity check failed')
        except BaseException:
            # This operation created the destination; never remove a preexisting DB.
            destination.unlink(missing_ok=True)
            raise
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('operation', choices=('backup', 'restore'))
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    try:
        copy_database(args.source, args.destination)
    except (OSError, ValueError, sqlite3.Error) as error:
        parser.exit(2, f'{error}\n')
    print(f'{args.operation}: verified SQLite copy created; existing databases were not replaced')


if __name__ == '__main__':
    main()
