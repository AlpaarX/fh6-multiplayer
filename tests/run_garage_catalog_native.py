#!/usr/bin/env python3
"""Actual catalogue/cache/popup header fixture; isolated from the game."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
from run_garage_thumbnail_native import ROOT, FLAGS

def main():
    assert (ROOT / 'build/launcher_stack.obj').is_file()
    env = dict(os.environ, WINEPREFIX='/tmp/fh6-account-native-fixture', WINEDEBUG='-all')
    with tempfile.TemporaryDirectory(prefix='fh6-catalog-cache-fixture-') as folder:
        obj, exe = (str(Path(folder) / f'fixture.{ext}') for ext in ('obj', 'exe'))
        subprocess.run(['clang', *FLAGS, '-c', 'tests/test_garage_catalog_native.c', '-o', obj], cwd=ROOT, check=True)
        subprocess.run(['lld-link', '/entry:entry', '/subsystem:console', '/nodefaultlib', '/machine:x64',
                        f'/out:{exe}', obj, 'build/launcher_stack.obj', '/usr/lib/wine/x86_64-windows/libkernel32.a',
                        '/usr/lib/wine/x86_64-windows/libucrtbase.a'], cwd=ROOT, check=True)
        result = subprocess.run(['wine', exe], cwd=ROOT, env=env, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.PIPE, timeout=60)
        print(result.stdout, end='')
        if result.returncode:
            print(result.stderr, end='')
            raise SystemExit(result.returncode)
        assert 'cache fixtures passed' in result.stdout
        print(json.dumps({'actual_headers': True, 'game_access': False, 'exit_code': result.returncode,
                          'output': result.stdout.strip()}, indent=2))

if __name__ == '__main__':
    main()
