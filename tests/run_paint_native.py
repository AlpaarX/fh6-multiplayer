#!/usr/bin/env python3
"""Build/run an isolated native paint regression fixture; never injects into FH6."""
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import run_launcher


def run(priority):
    flags = ['-isystem', '/usr/include/wine/windows', '-isystem', '/usr/include/wine/msvcrt',
             '-I.', '-Isrc', '-Itests', '--target=x86_64-w64-windows-gnu', '-O2',
             '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
             '-fno-stack-protector', '-fno-builtin']
    if priority != 4:
        flags.append('-DGARAGE_PAINT_RESOURCE_PRIORITY='+str(priority))
    subprocess.run(['clang', *flags, '-c', 'tests/test_paint_native.c',
                    '-o', 'build/test_paint_native.obj'], cwd=ROOT, check=True)
    subprocess.run(['lld-link', '/entry:entry', '/subsystem:console', '/nodefaultlib',
                    '/machine:x64', '/out:build/test_paint_native.exe',
                    'build/test_paint_native.obj', 'build/launcher_stack.obj',
                    '/usr/lib/wine/x86_64-windows/libkernel32.a',
                    '/usr/lib/wine/x86_64-windows/libadvapi32.a',
                    '/usr/lib/wine/x86_64-windows/libucrtbase.a'], cwd=ROOT, check=True)
    env = {**os.environ, 'STEAM_COMPAT_CLIENT_INSTALL_PATH': str(Path.home()/'.local/share/Steam'),
           'STEAM_COMPAT_DATA_PATH': str(run_launcher.DEFAULT_PREFIX),
           'PROTON_USE_XALIA': '0', 'WINEDEBUG': '-all'}
    print('Factory paint resource priority:', priority, flush=True)
    subprocess.run([str(run_launcher.DEFAULT_PROTON), 'runinprefix',
                    str(ROOT/'build/test_paint_native.exe')], cwd=ROOT, env=env,
                   timeout=30, check=True)


if __name__ == '__main__':
    subprocess.run(['make', '-s', 'build/launcher_stack.obj'], cwd=ROOT, check=True)
    for priority in (4, 1):
        run(priority)
