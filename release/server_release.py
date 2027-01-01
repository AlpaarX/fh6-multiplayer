"""Build a deterministic, unsigned, allowlisted server release; never publish it."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import zipfile
from server.package import FILES, ROOT


def release_bytes(version):
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+(?:-[a-z0-9]+(?:[.-][a-z0-9]+)*)?', version):
        raise ValueError('version: expected MAJOR.MINOR.PATCH with optional prerelease')
    members = {}
    for relative in FILES:
        source = ROOT / relative
        if source.is_symlink() or not source.is_file() or not source.resolve().is_relative_to(ROOT.resolve()):
            raise ValueError('source: expected an ordinary allowlisted server file')
        members['server/' + relative] = source.read_bytes()
    manifest = {'schema': 1, 'version': version, 'component': 'server',
                'compatibility': {'protocol': 1, 'configuration': 1, 'python': '>=3.10',
                                  'capacity': 2, 'mode': 'dedicated-legacy',
                                  'supported_protocols': [1, 2], 'supported_configurations': [1, 2],
                                  'supported_modes': ['dedicated-legacy', 'authenticated'],
                                  'authorization_renewal': True,
                                  'capabilities_version': 1, 'server_capabilities': 3},
                'signed': False,
                'files': {name: {'size': len(data), 'sha256': hashlib.sha256(data).hexdigest()}
                          for name, data in sorted(members.items())}}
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


def build(version, directory):
    data = release_bytes(version)
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    path = directory / f'fh6-server-{version}.zip'
    digest = hashlib.sha256(data).hexdigest()
    # A reused version may only identify identical bytes. Never replace a release.
    for target, value in ((path, data), (path.with_suffix('.zip.sha256'),
                                       f'{digest}  {path.name}\n'.encode())):
        try:
            with target.open('xb') as stream:
                stream.write(value)
        except FileExistsError:
            if target.read_bytes() != value:
                raise ValueError('release: version already exists with different contents')
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', required=True)
    parser.add_argument('--output-directory', default='build/server-releases')
    args = parser.parse_args()
    try:
        path = build(args.version, args.output_directory)
    except (ValueError, OSError) as error:
        parser.exit(2, f'{error}\n')
    print(path)


if __name__ == '__main__':
    main()
