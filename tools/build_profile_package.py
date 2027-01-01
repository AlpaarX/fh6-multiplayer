#!/usr/bin/env python3
"""Package the optional provider without game binaries or player capabilities."""
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    room = json.loads((ROOT / 'lan-room.json').read_text())
    files = {
        'build/PlayFabGameSave.dll': (ROOT / 'build/PlayFabGameSave.dll').read_bytes(),
        'tools/configure_server_profile.py': (ROOT / 'tools/configure_server_profile.py').read_bytes(),
        'tools/profile_server.py': (ROOT / 'tools/profile_server.py').read_bytes(),
        'tools/economy_store.py': (ROOT / 'tools/economy_store.py').read_bytes(),
        'tools/economy_admin.py': (ROOT / 'tools/economy_admin.py').read_bytes(),
        'tools/economy_client.py': (ROOT / 'tools/economy_client.py').read_bytes(),
        'economy.md': (ROOT / 'docs/server-economy.md').read_bytes(),
        'README.md': (ROOT / 'docs/server-profiles.md').read_bytes(),
        'lan-room.json': (json.dumps({key: room[key] for key in ('server', 'port', 'room')}, indent=2) + '\n').encode(),
    }
    # Canonical implementations accompany the stable tools/ compatibility wrappers.
    for name in ('server/__init__.py', 'server/services/__init__.py',
                 'server/services/profiles.py', 'server/services/economy.py',
                 'server/services/migrations.py'):
        files[name] = (ROOT / name).read_bytes()
    files['SHA256.txt'] = ''.join(hashlib.sha256(data).hexdigest() + '  ' + name + '\n'
                                   for name, data in sorted(files.items())).encode()
    archive = ROOT / 'build/fh6-server-profiles.zip'
    temporary = archive.with_suffix('.zip.tmp')
    with zipfile.ZipFile(temporary, 'w', zipfile.ZIP_DEFLATED) as output:
        for name, data in sorted(files.items()):
            output.writestr('fh6-server-profiles/' + name, data)
    temporary.replace(archive)
    archive.chmod(0o600)
    print(f'Optional provider package: {archive} ({archive.stat().st_size} bytes)')


if __name__ == '__main__':
    main()
