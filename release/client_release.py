"""Build an unsigned, credential-free client preview from two explicit native binaries."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import stat
import zipfile

ROOT = Path(__file__).resolve().parents[1]
NOTICE = ROOT / 'vendor/minhook/LICENSE.txt'
LIMIT = 16 * 1024 * 1024
SETTINGS = b'''[launcher]
server=127.0.0.1
port=20067
room=
game=
name=Player
client_mode=legacy
client_slot=2
'''
README = '''FORZA MULTIPLAYER - UNSIGNED CLIENT PREVIEW

1. Extract the complete ZIP into a new folder. On Windows, open
   ForzaMultiplayer.exe. Linux requires an already configured Wine/Proton runtime.
   Choose your installed supported game. Start it normally with your Xbox profile,
   enter Horizon Solo free roam, and park before connecting.
2. Ask the server owner for address, UDP port, and connection mode. Set the address
   and port in the launcher. ASCII hostnames up to 63 characters are supported;
   lookup runs off the UI with a three-second deadline. Status then waits up to
   1.5 seconds. The preset 127.0.0.1 points to your own computer; it
   does not refer to a public server. Use Status to query a running standalone server.
3. For a private legacy server, obtain its room key privately and enter it in
   Advanced settings. Two remote clients must choose different slots (1 and 2).
   For authenticated mode, select Authenticated and provision the owner's separate
   private server-auth.ini beside launcher.ini, or use an absolute auth_file path.
   The credential's address and port must match the selected server. Do not share
   another player's credentials. Authenticated mode does not fall back to legacy.
4. Choose Connect. Disconnect/F7 requests safe native cleanup; keep the client
   running until it completes. Resume the game if cleanup is waiting while paused.
   Hosting a dedicated server uses the separate server download on the owner's PC
   or headless machine. Local server... can check/start/status/stop that standalone
   server using its separately installed server/local_host.py and selected config.
   Windows also needs its installed Python executable; Linux's launcher wrapper
   supplies the independent user-service bridge when installed from the project.
   That Linux wrapper is not included in this Windows-style ZIP; direct Wine users
   can run the separate server command instead. Disconnect never stops this server.
   The launcher's legacy Host button is the earlier LAN flow.
5. This unsigned preview has no automatic updater or server bundled. Check updates
   cannot fetch a release in this layout; obtain the next reviewed ZIP separately.
   Keep launcher.ini and any private server-auth.ini locally when changing versions.

The ZIP contains no configured room key, player identity, account token, updater
feed, signing key, game data, or server state. Configure private access after
extraction. Never redistribute your configured launcher or credentials.

Compatibility: two players; legacy protocol 1 and authenticated protocol 2.
Authentication and native behavior need the matching server/client version.
Updated authenticated client/server pairs renew authorization automatically without
reconnecting; if renewal cannot complete, normal expiry requests safe cleanup.
This client also requires authenticated capability negotiation for world control
and renewal before native creation. Older servers without it are refused; update
both endpoints to this matching preview version. No legacy fallback occurs.
Profiles/economy switching and gameplay limitations remain under development.
Normal startup/Solo retains Xbox progress; runtime server-profile switching is
not implemented. This preview is not a signed installer or an Internet acceptance
claim. File hashes detect corruption against separately trusted values; they do
not authenticate the publisher. No live two-PC or Internet result is implied by
this package. See release.json for exact file hashes and compatibility metadata.
'''.encode('utf-8')


def regular_bytes(path, label, limit=LIMIT):
    path = Path(path)
    if path.is_symlink():
        raise ValueError(f'{label}: symlink inputs are not supported')
    try:
        info = path.stat()
    except OSError as error:
        raise ValueError(f'{label}: ordinary input file required') from error
    if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= limit:
        raise ValueError(f'{label}: ordinary nonempty input file of at most {limit} bytes required')
    with path.open('rb') as stream:
        data = stream.read(limit + 1)
    if not 0 < len(data) <= limit or len(data) != info.st_size:
        raise ValueError(f'{label}: input size changed or exceeds the artifact limit')
    return data


def release_bytes(version, launcher, client):
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9]+(?:[.-][a-z0-9]+)*)?', version):
        raise ValueError('version: expected MAJOR.MINOR.PATCH with optional prerelease')
    members = {
        'ForzaMultiplayer.exe': regular_bytes(launcher, 'launcher'),
        'fh6-client.exe': regular_bytes(client, 'client'),
        'launcher.ini': SETTINGS,
        'README.txt': README,
        'THIRD-PARTY-NOTICES.txt': b'MinHook v1.3.4\nhttps://github.com/TsudaKageyu/minhook\n\n' + regular_bytes(NOTICE, 'MinHook notice', 1024 * 1024),
    }
    manifest = {
        'schema': 1, 'version': version, 'component': 'client',
        'artifact_kind': 'unsigned-preview', 'signed': False,
        'compatibility': {'protocols': [1, 2], 'capacity': 2, 'default_mode': 'legacy',
                          'configuration': 1, 'automatic_updates': False, 'authorization_renewal': True,
                          'capabilities_version': 1, 'required_server_capabilities': 3},
        'files': {name: {'size': len(data), 'sha256': hashlib.sha256(data).hexdigest()}
                  for name, data in sorted(members.items())},
    }
    members['release.json'] = (json.dumps(manifest, sort_keys=True, indent=2) + '\n').encode()
    output = io.BytesIO()
    with zipfile.ZipFile(output, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name, data in sorted(members.items()):
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            archive.writestr(info, data)
    return output.getvalue()


def build(version, launcher, client, directory):
    data = release_bytes(version, launcher, client)
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    path = directory / f'fh6-client-{version}.zip'
    digest = hashlib.sha256(data).hexdigest()
    for target, value in ((path, data), (path.with_suffix('.zip.sha256'),
                                       f'{digest}  {path.name}\n'.encode())):
        try:
            with target.open('xb') as stream:
                stream.write(value)
        except FileExistsError:
            if target.is_symlink() or target.read_bytes() != value:
                raise ValueError('release: version already exists with different contents')
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', required=True)
    parser.add_argument('--launcher', type=Path, default=Path('build/launcher-ui.exe'))
    parser.add_argument('--client', type=Path, default=Path('build/fh6-client.exe'))
    parser.add_argument('--output-directory', type=Path, default=Path('build/client-releases'))
    args = parser.parse_args()
    try:
        path = build(args.version, args.launcher, args.client, args.output_directory)
    except (ValueError, OSError) as error:
        parser.exit(2, f'{error}\n')
    print(path)


if __name__ == '__main__':
    main()
