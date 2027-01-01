#!/usr/bin/env python3
"""Post-proof house queue startup fixture; local Win32 memory, isolated from FH6."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
from run_garage_thumbnail_native import ROOT, FLAGS


def main():
    subprocess.run(['make', '-s', 'build/launcher_stack.obj'], cwd=ROOT, check=True)
    # System Wine and the established fixture prefix; never the Steam/Proton
    # prefix, and never a game executable or process identifier.
    prefix = '/tmp/fh6-account-native-fixture'
    env = dict(os.environ, WINEPREFIX=prefix, WINEDEBUG='-all')
    with tempfile.TemporaryDirectory(prefix='fh6-startup-house-queue-fixture-') as folder:
        obj, exe = (str(Path(folder) / f'fixture.{ext}') for ext in ('obj', 'exe'))
        subprocess.run(['clang', *FLAGS, '-c', 'tests/test_startup_house_queue_native.c', '-o', obj],
                       cwd=ROOT, check=True)
        subprocess.run(['lld-link', '/entry:entry', '/subsystem:console', '/nodefaultlib',
                        '/machine:x64', f'/out:{exe}', obj, 'build/launcher_stack.obj',
                        '/usr/lib/wine/x86_64-windows/libkernel32.a',
                        '/usr/lib/wine/x86_64-windows/libadvapi32.a',
                        '/usr/lib/wine/x86_64-windows/libucrtbase.a'], cwd=ROOT, check=True)
        result = subprocess.run(['wine', exe], cwd=ROOT, env=env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
        print(result.stdout, end='')
        if result.returncode:
            print(result.stderr, end='')
            raise SystemExit(result.returncode)
        assert 'actual-header contract PASS' in result.stdout
        print(json.dumps({'actual_source': 'src/startup/startup_house_queue_native.h', 'game_access': False,
                          'wine_prefix': prefix, 'exit_code': result.returncode,
                          'output': result.stdout.strip()}, indent=2))


if __name__ == '__main__':
    main()
