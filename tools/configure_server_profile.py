#!/usr/bin/env python3
"""Preview or install the startup provider; the game must be closed to apply."""
import argparse
import configparser
import hashlib
import json
import os
from pathlib import Path
import secrets
import subprocess
import tempfile
import re
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
ORIGINAL_SHA256 = '5aa53e643c63edc50888ed2eb1b3675cb0f7107d355cfb1a662e6526c9849c44'


def game_running():
    if os.name == 'nt':
        result = subprocess.check_output(['tasklist', '/FI', 'IMAGENAME eq forzahorizon6.exe', '/FO', 'CSV', '/NH'], text=True)
        return 'forzahorizon6.exe' in result.casefold()
    for process in Path('/proc').iterdir():
        if not process.name.isdecimal():
            continue
        try:
            name = (process / 'cmdline').read_bytes().split(b'\0')[0].replace(b'\\', b'/').rsplit(b'/', 1)[-1]
            if name.lower() == b'forzahorizon6.exe':
                return True
        except OSError:
            pass
    return False


def atomic_write(path, data):
    fd, temporary = tempfile.mkstemp(prefix=path.name + '.', dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as out:
            out.write(data)
            out.flush()
            os.fsync(out.fileno())
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def install(game, proxy, mode, endpoint, room, cache, apply=False, launcher_config=None):
    parts = urlsplit(endpoint)
    if (parts.scheme not in ('http', 'https') or not parts.hostname or parts.username or parts.password or
            parts.path != '/v1/profile' or parts.query or parts.fragment or '\n' in endpoint or '\r' in endpoint):
        raise ValueError('Endpoint must be http(s)://HOST:PORT/v1/profile')
    if not re.fullmatch('[0-9a-f]{32}', room) or not re.fullmatch(r'[A-Za-z]:\\[^\r\n]+', cache):
        raise ValueError('Invalid room key or absolute Windows cache path')
    target = game / 'PlayFabGameSave.dll'
    backup = game / 'PlayFabGameSave_xbox.dll'
    manifest = game / 'fh6-profile-install.json'
    ini = game / 'fh6-server-profile.ini'
    current = target.read_bytes()
    current_hash = hashlib.sha256(current).hexdigest()
    if backup.exists():
        if hashlib.sha256(backup.read_bytes()).hexdigest() != ORIGINAL_SHA256:
            raise ValueError('Original DLL backup does not match the supported game')
        installed = json.loads(manifest.read_text())['proxy_sha256'] if manifest.exists() else None
        if current_hash not in (ORIGINAL_SHA256, installed):
            raise ValueError('Installed save provider changed; refusing to replace it')
    elif current_hash != ORIGINAL_SHA256:
        raise ValueError('Unsupported original PlayFabGameSave.dll')
    config = configparser.ConfigParser(interpolation=None)
    if ini.exists():
        content = ini.read_bytes()
        config.read_string(content.decode('utf-16' if content.startswith((b'\xff\xfe', b'\xfe\xff')) else 'utf-8-sig'))
    previous = config['profile'] if config.has_section('profile') else {}
    token = previous.get('token') or secrets.token_hex(32)
    if len(token) != 64 or any(ch not in '0123456789abcdef' for ch in token):
        raise ValueError('Invalid existing player identity; preserve the INI and repair it before applying')
    # Cache is private to this player/server; native code creates a new run
    # directory for each download and preserves unsuccessful uploads locally.
    room_id = hashlib.sha256(bytes.fromhex(room)).hexdigest()[:16]
    player_id = hashlib.sha256(bytes.fromhex(token)).hexdigest()[:16]
    cache = cache.rstrip('\\') + '\\' + room_id + '\\' + player_id
    text = ('[profile]\nmode=' + mode + '\nendpoint=' + endpoint + '\nroom=' + room +
            '\ntoken=' + token + '\ncache=' + cache + '\n')
    print(f'Provider: {target}\nOriginal preserved: {backup}\nSelected profile: {mode}\nSettings: {ini}')
    if not apply:
        print('Preview only. Close the game, then add --apply to install.')
        return
    if game_running():
        raise ValueError('Close the game normally before changing the startup save provider')
    blob = proxy.read_bytes()
    if not backup.exists():
        with backup.open('xb') as out:
            out.write(current)
            out.flush()
            os.fsync(out.fileno())
    # Enable the provider only after its original and proxy are both on disk.
    # An interrupted update retains an Xbox-forwarding provider or fails closed.
    atomic_write(target, blob)
    atomic_write(manifest, (json.dumps({'proxy_sha256': hashlib.sha256(blob).hexdigest()}, indent=2) + '\n').encode())
    atomic_write(ini, text.encode('utf-16'))
    if launcher_config is not None and launcher_config.exists():
        settings = configparser.ConfigParser(interpolation=None)
        settings.read(launcher_config)
        if not settings.has_section('launcher'):
            settings.add_section('launcher')
        settings['launcher']['server_profiles'] = '1' if mode == 'server' else '0'
        import io
        output = io.StringIO()
        settings.write(output)
        atomic_write(launcher_config, output.getvalue().encode('utf-8'))
    print('Installed. Next startup uses the Xbox profile.' if mode == 'xbox' else
          'Installed experimental startup server profile. This does not switch profiles on server join.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game-dir', type=Path, default=ROOT.parent/'Forza Horizon 6/game')
    parser.add_argument('--proxy', type=Path, default=ROOT / 'build/PlayFabGameSave.dll')
    parser.add_argument('--mode', choices=('server', 'xbox'), default='xbox',
                        help='Xbox startup by default; server is an experimental startup-only test mode')
    parser.add_argument('--config', type=Path, default=ROOT / 'lan-room.json')
    parser.add_argument('--endpoint')
    parser.add_argument('--cache', default=r'C:\users\steamuser\AppData\Local\FH6PrivateProfiles' if os.name != 'nt'
                        else str(Path(os.environ['LOCALAPPDATA']) / 'FH6PrivateProfiles'))
    parser.add_argument('--apply', action='store_true')
    parser.add_argument('--launcher-config', type=Path, default=ROOT / 'launcher-state/launcher.ini')
    args = parser.parse_args()
    room = json.loads(args.config.read_text())
    endpoint = args.endpoint or f"http://{room['server']}:20068/v1/profile"
    try:
        install(args.game_dir, args.proxy, args.mode, endpoint, room['room'].lower(), args.cache, args.apply, args.launcher_config)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f'Profile setup: {error}\n')


if __name__ == '__main__':
    main()
