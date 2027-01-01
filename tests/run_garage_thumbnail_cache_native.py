#!/usr/bin/env python3
"""Post-proof actual-header cache/readiness fixtures, isolated from FH6."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
from run_garage_thumbnail_native import ROOT, FLAGS

def main():
    assert (ROOT / 'build/launcher_stack.obj').is_file()
    results = []
    env = dict(os.environ, WINEPREFIX='/tmp/fh6-account-native-fixture', WINEDEBUG='-all')
    for stem in ('render', 'readiness'):
        with tempfile.TemporaryDirectory(prefix='fh6-thumbnail-cache-fixture-') as folder:
            obj, exe = (str(Path(folder) / f'fixture.{ext}') for ext in ('obj', 'exe'))
            subprocess.run(['clang', *FLAGS, '-c', f'tests/test_garage_thumbnail_{stem}_native.c', '-o', obj], cwd=ROOT, check=True)
            subprocess.run(['lld-link', '/entry:entry', '/subsystem:console', '/nodefaultlib', '/machine:x64',
                            f'/out:{exe}', obj, 'build/launcher_stack.obj', '/usr/lib/wine/x86_64-windows/libkernel32.a',
                            '/usr/lib/wine/x86_64-windows/libucrtbase.a'], cwd=ROOT, check=True)
            result = subprocess.run(['wine', exe], cwd=ROOT, env=env, text=True, stdout=subprocess.PIPE,
                                    stderr=subprocess.PIPE, timeout=60)
            print(result.stdout, end='')
            if result.returncode:
                print(result.stderr, end='')
                raise SystemExit(result.returncode)
            assert 'PASS' in result.stdout
            results.append({'fixture': stem, 'exit_code': result.returncode, 'output': result.stdout.strip()})
    print(json.dumps({'actual_headers': True, 'game_access': False, 'results': results}, indent=2))

if __name__ == '__main__':
    main()
