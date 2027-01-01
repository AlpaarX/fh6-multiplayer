"""Validate matching review artifacts and passing offline receipts; never publish."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import stat
import subprocess
import zipfile
from .evidence import ROOT, source_digest

LIMIT = 64 * 1024 * 1024


class GateError(ValueError):
    pass


def unique(pairs):
    value = {}
    for key, item in pairs:
        if key in value:
            raise GateError('Duplicate JSON field')
        value[key] = item
    return value


def document(data):
    try:
        return json.loads(data, object_pairs_hook=unique)
    except (ValueError, UnicodeError, RecursionError) as error:
        raise GateError('Invalid bounded JSON document') from error


def archive(path, component):
    path = Path(path)
    if path.is_symlink() or not path.is_file() or path.stat().st_size > LIMIT:
        raise GateError('Expected an ordinary bounded artifact')
    try:
        with zipfile.ZipFile(path) as zipped:
            entries = zipped.infolist()
            names = [entry.filename for entry in entries]
            if len(names) != len(set(names)) or len(names) > 128 or 'release.json' not in names:
                raise GateError('Artifact member set is invalid')
            if sum(entry.file_size for entry in entries) > LIMIT:
                raise GateError('Artifact expands beyond its bound')
            for entry in entries:
                parts = PurePosixPath(entry.filename)
                mode = entry.external_attr >> 16
                if parts.is_absolute() or '..' in parts.parts or '\\' in entry.filename or entry.is_dir() or stat.S_ISLNK(mode):
                    raise GateError('Artifact contains an unsafe member')
            if zipped.getinfo('release.json').file_size > 65536:
                raise GateError('Manifest exceeds bound')
            manifest = document(zipped.read('release.json'))
            if (type(manifest) is not dict or type(manifest.get('schema')) is not int or manifest.get('schema') != 1 or
                    manifest.get('component') != component or manifest.get('signed') is not False or
                    type(manifest.get('version')) is not str or
                    not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9]+(?:[.-][a-z0-9]+)*)?', manifest['version']) or
                    type(manifest.get('files')) is not dict or set(names) != set(manifest['files'])|{'release.json'}):
                raise GateError('Artifact manifest is incompatible')
            blobs = {}
            for name, metadata in manifest['files'].items():
                if (type(metadata) is not dict or set(metadata) != {'size', 'sha256'} or
                        type(metadata['size']) is not int or not 0 <= metadata['size'] <= LIMIT or
                        type(metadata['sha256']) is not str or not re.fullmatch('[a-f0-9]{64}', metadata['sha256'])):
                    raise GateError('Artifact file metadata is invalid')
                data = zipped.read(name)
                if len(data) != metadata['size'] or hashlib.sha256(data).hexdigest() != metadata['sha256']:
                    raise GateError('Artifact content/hash mismatch')
                blobs[name] = data
    except (OSError, zipfile.BadZipFile, RuntimeError, KeyError) as error:
        raise GateError('Cannot validate artifact') from error
    return manifest, blobs


def receipt(path, mode, fingerprint):
    path = Path(path)
    if path.is_symlink() or not path.is_file() or path.stat().st_size > 65536:
        raise GateError('Expected a bounded ordinary check receipt')
    value = document(path.read_bytes())
    if (type(value) is not dict or type(value.get('schema')) is not int or value.get('schema') != 1 or value.get('mode') != mode or
            value.get('outcome') != 'pass' or value.get('source_sha256') != fingerprint):
        raise GateError('Checks missing, failed, or stale for current source')
    if mode == 'source' and (type(value.get('tests')) is not int or value['tests'] <= 0 or
                             type(value.get('failures')) is not int or value['failures'] != 0 or
                             type(value.get('errors')) is not int or value['errors'] != 0 or
                             type(value.get('skipped')) is not int or not 0 <= value['skipped'] <= value['tests']):
        raise GateError('Source receipt has no successful test evidence')
    if mode == 'native':
        binaries = value.get('binaries')
        if (type(binaries) is not dict or set(binaries) != {'launcher-ui.exe', 'fh6-client.exe'} or
                any(type(digest) is not str or not re.fullmatch('[a-f0-9]{64}', digest)
                    for digest in binaries.values())):
            raise GateError('Native receipt has invalid binary evidence')
    # Unknown receipt fields are allowed as additive metadata; all consumed fields are strict.
    return value


def verify_signature(artifact, signature, public_key):
    for path, maximum in ((Path(signature), 8192), (Path(public_key), 65536)):
        if path.is_symlink() or not path.is_file() or not 0 < path.stat().st_size <= maximum:
            raise GateError('Expected an explicit bounded signature/public key file')
    result = subprocess.run(['openssl', 'dgst', '-sha256', '-verify', str(public_key),
                             '-signature', str(signature), str(artifact)],
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=15)
    if result.returncode:
        raise GateError('Detached signature verification failed')


def verify(client, server, source_receipt, native_receipt, *, root=ROOT,
           client_signature=None, server_signature=None, public_key=None):
    from server.package import FILES
    root = Path(root)
    fingerprint = source_digest(root)
    source = receipt(source_receipt, 'source', fingerprint)
    native = receipt(native_receipt, 'native', fingerprint)
    client_manifest, client_files = archive(client, 'client')
    server_manifest, server_files = archive(server, 'server')
    if client_manifest['version'] != server_manifest['version']:
        raise GateError('Client/server release versions do not match')
    for manifest in (client_manifest, server_manifest):
        compatibility = manifest.get('compatibility', {})
        if (type(compatibility) is not dict or type(compatibility.get('capacity')) is not int or compatibility.get('capacity') != 2 or
                compatibility.get('authorization_renewal') is not True):
            raise GateError('Client/server compatibility does not match current contract')
    for manifest, field in ((client_manifest, 'protocols'), (server_manifest, 'supported_protocols')):
        protocols = manifest['compatibility'].get(field)
        if type(protocols) is not list or any(type(protocol) is not int for protocol in protocols) or protocols != [1, 2]:
            raise GateError('Client/server protocol compatibility differs')
    for manifest, field in ((client_manifest, 'required_server_capabilities'), (server_manifest, 'server_capabilities')):
        compatibility = manifest['compatibility']
        if (type(compatibility.get('capabilities_version')) is not int or compatibility['capabilities_version'] != 1 or
                type(compatibility.get(field)) is not int or compatibility[field] != 3):
            raise GateError('Client/server capability negotiation differs from current contract')
    expected_client = {'ForzaMultiplayer.exe', 'fh6-client.exe', 'launcher.ini', 'README.txt', 'THIRD-PARTY-NOTICES.txt'}
    if set(client_files) != expected_client or set(server_files) != {'server/'+name for name in FILES}:
        raise GateError('Artifact contains unexpected/missing release members')
    for artifact_name, build_name in (('ForzaMultiplayer.exe', 'launcher-ui.exe'), ('fh6-client.exe', 'fh6-client.exe')):
        digest = hashlib.sha256(client_files[artifact_name]).hexdigest()
        if native.get('binaries', {}).get(build_name) != digest:
            raise GateError('Client binary was not certified by the native receipt')
    from .client_release import SETTINGS, README, NOTICE
    expected_notice = b'MinHook v1.3.4\nhttps://github.com/TsudaKageyu/minhook\n\n' + NOTICE.read_bytes()
    if client_files['README.txt'] != README or client_files['THIRD-PARTY-NOTICES.txt'] != expected_notice:
        raise GateError('Client release instructions/notices are stale')
    if client_files['launcher.ini'] != SETTINGS:
        raise GateError('Client settings are not the credential-free template')
    for name in FILES:
        if server_files['server/'+name] != (root/'server'/name).read_bytes():
            raise GateError('Server artifact is stale for current source')
    signatures = (client_signature, server_signature, public_key)
    if any(signatures):
        if not all(signatures):
            raise GateError('Both detached signatures and the explicit trusted public key are required')
        verify_signature(client, client_signature, public_key)
        verify_signature(server, server_signature, public_key)
    return dict(schema=1, status='review-ready', version=client_manifest['version'],
                source_sha256=fingerprint, source_tests=source['tests'], skipped=source.get('skipped', 0),
                client_sha256=hashlib.sha256(Path(client).read_bytes()).hexdigest(),
                server_sha256=hashlib.sha256(Path(server).read_bytes()).hexdigest(),
                signed=False, detached_signatures_verified=all(signatures), live_acceptance='not-established', publication='not-performed')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--client', required=True, type=Path)
    parser.add_argument('--server', required=True, type=Path)
    parser.add_argument('--source-receipt', required=True, type=Path)
    parser.add_argument('--native-receipt', required=True, type=Path)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--client-signature', type=Path)
    parser.add_argument('--server-signature', type=Path)
    parser.add_argument('--public-key', type=Path, help='explicit trusted public key; never reads a private key')
    args = parser.parse_args()
    try:
        value = verify(args.client, args.server, args.source_receipt, args.native_receipt,
                       client_signature=args.client_signature, server_signature=args.server_signature, public_key=args.public_key)
        if args.output:
            from .evidence import write_receipt
            write_receipt(args.output, value)
    except (GateError, OSError, subprocess.TimeoutExpired) as error:
        parser.exit(2, f'Release review refused: {error}\n')
    print(json.dumps(value, sort_keys=True))


if __name__ == '__main__':
    main()
