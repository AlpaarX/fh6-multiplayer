#!/usr/bin/env python3
"""Build a private module instance observer; never loads it into the game."""
import hashlib
from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parents[1]
FLAGS=['-isystem','/usr/include/wine/windows','-isystem','/usr/include/wine/msvcrt','-I.','-Isrc','-Itools/native','--target=x86_64-w64-windows-gnu','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function','-fno-stack-protector','-fno-builtin']
LIBS=['/usr/lib/wine/x86_64-windows/libkernel32.a','/usr/lib/wine/x86_64-windows/libadvapi32.a','/usr/lib/wine/x86_64-windows/libucrtbase.a']
def run(args):subprocess.run(args,cwd=ROOT,check=True)
def main():
    run(['make','-s','build/launcher_stack.obj'])
    run(['clang',*FLAGS,'-c','tools/native/car_cache_observer.c','-o','build/car_cache_observer.obj'])
    run(['lld-link','/dll','/entry:DllMain','/nodefaultlib','/machine:x64','/out:build/car-cache-observer.dll','build/car_cache_observer.obj','build/launcher_stack.obj',*LIBS])
    blob=(ROOT/'build/car-cache-observer.dll').read_bytes()
    rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
    (ROOT/'build/car_cache_observer_blob.h').write_text(f'#define CACHE_OBSERVER_SHA L"{hashlib.sha256(blob).hexdigest()}"\nstatic const unsigned char cache_observer_blob[]={{\n'+',\n'.join(rows)+'\n};\n')
    run(['clang',*FLAGS,'-c','tools/native/car_cache_observer_host.c','-o','build/car_cache_observer_host.obj'])
    run(['lld-link','/entry:entry','/subsystem:console','/nodefaultlib','/machine:x64','/out:build/car-cache-observer.exe','build/car_cache_observer_host.obj','build/launcher_stack.obj',*LIBS])
    print('Built private instance observer DLL/host; not loaded; no executable-code hooks.')
if __name__=='__main__':main()
