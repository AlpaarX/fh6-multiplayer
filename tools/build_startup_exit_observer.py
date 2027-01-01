"""Build the read-only startup exit observer; does not launch it or access FH6."""
from pathlib import Path
import subprocess

ROOT=Path(__file__).resolve().parents[1]
BUILD=ROOT/'build'
BUILD.mkdir(exist_ok=True)
stack=BUILD/'launcher_stack.obj'
if not stack.is_file():
    raise SystemExit('Missing build/launcher_stack.obj; build that existing target first.')

subprocess.run([
    'clang','-isystem','/usr/include/wine/windows','-isystem','/usr/include/wine/msvcrt',
    '-I.','-Isrc','-Itools/native','--target=x86_64-w64-windows-gnu','-O2','-Wall',
    '-Wextra','-Werror','-Wno-unused-function','-fno-stack-protector','-fno-builtin',
    '-c','tools/native/startup_exit_observer.c','-o','build/startup_exit_observer.obj',
],cwd=ROOT,check=True)
subprocess.run([
    'lld-link','/entry:entry','/subsystem:console','/nodefaultlib','/machine:x64',
    '/out:build/startup-exit-observer.exe','build/startup_exit_observer.obj',str(stack),
    '/usr/lib/wine/x86_64-windows/libkernel32.a',
    '/usr/lib/wine/x86_64-windows/libadvapi32.a',
    '/usr/lib/wine/x86_64-windows/libucrtbase.a',
    '/usr/lib/wine/x86_64-windows/libshell32.a',
],cwd=ROOT,check=True)
print('Built build/startup-exit-observer.exe (read-only; not launched)')
