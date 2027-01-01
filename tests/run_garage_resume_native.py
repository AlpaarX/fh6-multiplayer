#!/usr/bin/env python3
"""Isolated production resume admission and successful-delivery regression."""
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
             '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-fno-stack-protector', '-fno-builtin']
    text = (ROOT/'src/motion/pose_network.h').read_text()
    start = text.index('static BOOL net_car_tick(')
    brace = text.index('{', start)
    depth, end = 1, brace+1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    env = {**os.environ, 'STEAM_COMPAT_CLIENT_INSTALL_PATH': str(Path.home()/'.local/share/Steam'),
           'STEAM_COMPAT_DATA_PATH': str(run_launcher.DEFAULT_PREFIX), 'PROTON_USE_XALIA': '0', 'WINEDEBUG': '-all'}
    assert (ROOT/'build/launcher_stack.obj').is_file()
    with tempfile.TemporaryDirectory(prefix='fh6-resume-fixture-') as folder:
        path = Path(folder)
        (path/'net_car_tick_fixture.h').write_text(text[start:end]+'\n')
        for fixture in ('test_garage_resume_native', 'test_garage_delivery_native'):
            obj, exe = (str(path/(fixture+'.'+ext)) for ext in ('obj', 'exe'))
            subprocess.run(['clang', *flags, '-I'+folder, '-c', 'tests/'+fixture+'.c', '-o', obj], cwd=ROOT, check=True)
            subprocess.run(['lld-link', '/entry:entry', '/subsystem:console', '/nodefaultlib', '/machine:x64',
                            '/out:'+exe, obj, 'build/launcher_stack.obj',
                            '/usr/lib/wine/x86_64-windows/libkernel32.a',
                            '/usr/lib/wine/x86_64-windows/libucrtbase.a'], cwd=ROOT, check=True)
            subprocess.run([str(run_launcher.DEFAULT_PROTON), 'runinprefix', exe], cwd=ROOT, env=env, check=True, timeout=30)

if __name__ == '__main__':
    main()
