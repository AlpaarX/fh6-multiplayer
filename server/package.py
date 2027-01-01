"""Build a source-only server ZIP with an explicit allowlist; never include runtime data."""
import argparse
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parent
FILES = ('__init__.py', '__main__.py', 'config.py', 'runtime.py', 'auth.py', 'players.py', 'package.py',
         'local_host.py', 'setup.py', 'diagnostics.py', 'services/__init__.py', 'services/profiles.py', 'services/economy.py', 'services/accounts.py', 'services/migrations.py', 'services/catalogue.py', 'data/autoshow-b8c18ec8.json',
         'server.example.ini', 'server.auth.example.ini', 'players.example.json', 'README.md', 'protocol/__init__.py',
         'protocol/pose_protocol.py', 'protocol/session_protocol.py', 'protocol/account_protocol.py', 'protocol/car_protocol.py', 'protocol/garage_protocol.py',
         'protocol/purchase_protocol.py')


def package(destination):
    destination = Path(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(destination, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
        for relative in FILES:
            archive.write(ROOT / relative, 'server/' + relative)
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    print(package(args.output))


if __name__ == '__main__':
    main()
