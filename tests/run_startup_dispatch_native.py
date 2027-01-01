#!/usr/bin/env python3
"""Post-proof actual dispatcher lifecycle; isolated Win32 threads, never FH6."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
from run_garage_thumbnail_native import ROOT, FLAGS


def main():
    subprocess.run(['make', '-s', 'build/launcher_stack.obj'], cwd=ROOT, check=True)
    prefix = '/tmp/fh6-account-native-fixture'
    env = dict(os.environ, WINEPREFIX=prefix, WINEDEBUG='-all')
    with tempfile.TemporaryDirectory(prefix='fh6-startup-dispatch-fixture-') as folder:
        obj, exe = (str(Path(folder) / f'fixture.{ext}') for ext in ('obj', 'exe'))
        subprocess.run(['clang', *FLAGS, '-Itests', '-c', 'tests/test_startup_dispatch_native.c', '-o', obj],
                       cwd=ROOT, check=True)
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
        assert 'actual-header lifecycle PASS' in result.stdout
        print(json.dumps({'actual_header': 'src/startup/startup_flow_dispatch_native.h',
                          'game_access': False, 'wine_prefix': prefix,
                          'exit_code': result.returncode, 'output': result.stdout.strip()}, indent=2))


if __name__ == '__main__':
    main()
