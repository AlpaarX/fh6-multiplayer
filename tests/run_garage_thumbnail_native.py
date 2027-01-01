#!/usr/bin/env python3
"""Build/run isolated postproof thumbnail fixtures; never accesses FH6."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
FLAGS = [
    '-isystem', '/usr/include/wine/windows', '-isystem', '/usr/include/wine/msvcrt',
    '-I.', '-Isrc', '-Itools/native', '--target=x86_64-w64-windows-gnu',
    '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
    '-fno-stack-protector', '-fno-builtin',
]

def main():
    # Reuse only the project's assembly stack-probe helper, not a client build.
    subprocess.run(['make', '-s', 'build/launcher_stack.obj'], cwd=ROOT, check=True)
    results = []
    env = dict(os.environ, WINEPREFIX='/tmp/fh6-account-native-fixture', WINEDEBUG='-all')
    for mode in (0, 1):
        with tempfile.TemporaryDirectory(prefix='fh6-thumbnail-fixture-') as folder:
            obj = str(Path(folder) / 'fixture.obj')
            exe = str(Path(folder) / 'fixture.exe')
            subprocess.run(['clang', *FLAGS, f'-DGPM_FAST_VERIFY={mode}', '-c',
                            'tests/test_garage_thumbnail_native.c', '-o', obj], cwd=ROOT, check=True)
            subprocess.run(['lld-link', '/entry:entry', '/subsystem:console', '/nodefaultlib',
                            '/machine:x64', f'/out:{exe}', obj, 'build/launcher_stack.obj',
                            '/usr/lib/wine/x86_64-windows/libkernel32.a',
                            '/usr/lib/wine/x86_64-windows/libucrtbase.a'], cwd=ROOT, check=True)
            result = subprocess.run(['wine', exe], cwd=ROOT, env=env, text=True,
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
            print(result.stdout, end='')
            if result.returncode:
                print(result.stderr, end='')
                raise SystemExit(result.returncode)
            assert f'fixtures passed mode {mode}' in result.stdout
            results.append({'fast_verify': mode, 'exit_code': result.returncode,
                            'output': result.stdout.strip()})
    print(json.dumps({'actual_headers': True, 'game_access': False, 'results': results}, indent=2))

if __name__ == '__main__':
    main()
