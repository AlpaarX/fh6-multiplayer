"""Offline check receipts bound to the current source and production binaries."""
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE_DIRS = ('src', 'tests', 'tools', 'server', 'release', 'vendor', '.github')
SOURCE_SUFFIXES = {'.py', '.c', '.h', '.S', '.sh', '.yml', '.yaml', '.rc', '.def', '.toml'}
BINARIES = ('launcher-ui.exe', 'fh6-client.exe')


def source_digest(root=ROOT):
    root = Path(root)
    files = [root/name for name in ('Makefile', '.dockerignore', '.gitignore', 'release/Containerfile', 'release/toolchain.lock.json',
                                   'server/server.example.ini', 'server/server.auth.example.ini', 'server/players.example.json',
                                   'vendor/minhook/LICENSE.txt')]
    files.extend(path for path in root.iterdir() if path.is_file() and path.suffix in {'.py', '.ps1', '.desktop'})
    for folder in SOURCE_DIRS:
        base = root/folder
        if base.is_dir():
            files.extend(path for path in base.rglob('*')
                         if path.is_file() and not path.is_symlink()
                         and path.suffix in SOURCE_SUFFIXES and '__pycache__' not in path.parts)
    fixtures = root/'tests/fixtures'
    if fixtures.is_dir():
        files.extend(path for path in fixtures.rglob('*') if path.is_file() and not path.is_symlink()
                     and path.suffix in {'.json', '.bin'})
    digest = hashlib.sha256()
    for path in sorted(set(files), key=lambda item: item.relative_to(root).as_posix()):
        if not path.is_file():
            continue
        name = path.relative_to(root).as_posix().encode()
        digest.update(name+b'\0'+hashlib.sha256(path.read_bytes()).digest())
    return digest.hexdigest()


def file_digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def write_receipt(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    # New-path output prevents an old green receipt being silently replaced.
    with path.open('x', encoding='utf-8') as stream:
        json.dump(value, stream, indent=2, sort_keys=True)
        stream.write('\n')
