"""Run offline checks without Wine, the game, or the installed publisher identity."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
HOST_FIXTURES = ('native-map-fixture', 'world-native-fixture', 'world-loading-fixture',
                 'independent-trainer-fixture')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=('source', 'native'))
    parser.add_argument('--receipt', type=Path, help='write a new-path offline evidence receipt')
    args = parser.parse_args()
    from .evidence import source_digest, file_digest, write_receipt, BINARIES
    (ROOT/'build').mkdir(exist_ok=True)
    before = source_digest()
    def finish(code, **details):
        after = source_digest()
        if before != after:
            print('Source changed during checks; no passing receipt can be issued.', file=sys.stderr)
            code = 1
        receipt = dict(schema=1, mode=args.mode, outcome='pass' if code == 0 else 'fail',
                       source_sha256=after, **details)
        if args.mode == 'native' and code == 0:
            receipt['binaries'] = {name: file_digest(ROOT/'build'/name) for name in BINARIES}
        if args.receipt:
            write_receipt(args.receipt, receipt)
        return code
    needed = ('python3', 'cc', 'clang', 'openssl', 'ld.lld', 'llvm-nm', 'llvm-readobj', 'llvm-objcopy') if args.mode == 'source' else ('make', 'clang', 'lld-link', 'ld.lld')
    missing = [name for name in needed if not shutil.which(name)]
    if missing:
        parser.exit(2, 'Missing tools: ' + ', '.join(missing) + '\n')
    if args.mode == 'source':
        # Signing regression tests use an isolated temporary identity rather than
        # calling prepare_update_key or touching a developer's publisher key.
        import os
        import tempfile
        import unittest
        from unittest.mock import patch
        sys.path.insert(0, str(ROOT / 'tools'))
        import launcher_release
        with tempfile.TemporaryDirectory(prefix='fh6-check-') as temporary:
            key = Path(temporary) / 'fixture.pem'
            subprocess.run(['openssl', 'genpkey', '-algorithm', 'RSA', '-pkeyopt',
                            'rsa_keygen_bits:2048', '-out', str(key)], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            with patch.object(launcher_release, 'KEY', key), patch.object(launcher_release, 'prepare'), \
                 patch.dict(os.environ, {'FH6_RUN_UPDATER_TESTS': '0', 'FH6_RUN_PROFILE_TESTS': '0'}):
                suite = unittest.defaultTestLoader.discover(str(ROOT), top_level_dir=str(ROOT))
                result = unittest.TextTestRunner(verbosity=2).run(suite)
        return finish(0 if result.wasSuccessful() else 1, tests=result.testsRun,
                      skipped=len(result.skipped), failures=len(result.failures), errors=len(result.errors))
    # No launcher starter: building it prepares a publisher identity. UI/client
    # cross-compilation and host-native fixtures need no game or Wine execution.
    command = ['make', 'production', 'build/ForzaMultiplayer.exe', *HOST_FIXTURES]
    return finish(subprocess.call(command, cwd=ROOT))


if __name__ == '__main__':
    raise SystemExit(main())
