#!/usr/bin/env python3
"""Build/run the actual pause-car getter header in an isolated fixture."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import run_launcher

def main():
    flags = ['-isystem', '/usr/include/wine/windows', '-isystem', '/usr/include/wine/msvcrt',
             '-I.', '-Isrc', '-Itests', '-Itools/native', '--target=x86_64-w64-windows-gnu',
             '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
             '-fno-stack-protector', '-fno-builtin']
    assert (ROOT/'build/launcher_stack.obj').is_file()
    with tempfile.TemporaryDirectory(prefix='fh6-car-bar-fixture-') as folder:
        obj, exe = (str(Path(folder)/f'fixture.{ext}') for ext in ('obj', 'exe'))
        subprocess.run(['clang', *flags, '-c', 'tests/test_garage_car_bar_native.c', '-o', obj], cwd=ROOT, check=True)
        subprocess.run(['lld-link', '/entry:entry', '/subsystem:console', '/nodefaultlib', '/machine:x64',
                        '/out:'+exe, obj, 'build/launcher_stack.obj',
                        '/usr/lib/wine/x86_64-windows/libkernel32.a',
                        '/usr/lib/wine/x86_64-windows/libucrtbase.a'], cwd=ROOT, check=True)
        env = {**os.environ, 'STEAM_COMPAT_CLIENT_INSTALL_PATH': str(Path.home()/'.local/share/Steam'),
               'STEAM_COMPAT_DATA_PATH': str(run_launcher.DEFAULT_PREFIX),
               'PROTON_USE_XALIA': '0', 'WINEDEBUG': '-all'}
        subprocess.run([str(run_launcher.DEFAULT_PROTON), 'runinprefix', exe], cwd=ROOT,
                       env=env, check=True, timeout=30)

if __name__ == '__main__':
    main()
