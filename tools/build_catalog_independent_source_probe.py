#!/usr/bin/env python3
"""Build a standalone native catalogue source lifecycle probe; never loads it into the game."""
import hashlib
from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parents[1]
FLAGS=['-isystem','/usr/include/wine/windows','-isystem','/usr/include/wine/msvcrt','-I.','-Isrc','-Itools/native','--target=x86_64-w64-windows-gnu','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function','-fno-stack-protector','-fno-builtin']
LIBS=['/usr/lib/wine/x86_64-windows/libkernel32.a','/usr/lib/wine/x86_64-windows/libadvapi32.a','/usr/lib/wine/x86_64-windows/libucrtbase.a']
def run(args):subprocess.run(args,cwd=ROOT,check=True)
def main():
    run(['make' ,'-s','build/launcher_stack.obj'])
    run(['clang',*FLAGS,'-c','tools/native/catalog_independent_source_probe.c','-o','build/catalog_independent_source_probe.obj'])
    run(['lld-link','/dll','/entry:DllMain','/nodefaultlib','/machine:x64','/out:build/catalog-independent-source-probe.dll','build/catalog_independent_source_probe.obj','build/launcher_stack.obj',*LIBS])
    blob=(ROOT/'build/catalog-independent-source-probe.dll').read_bytes()
    rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
    (ROOT/'build/catalog_independent_source_probe_blob.h').write_text(f'#define CATALOG_PROBE_SHA L"{hashlib.sha256(blob).hexdigest()}"\nstatic const unsigned char catalog_independent_source_probe_blob[]={{\n'+',\n'.join(rows)+'\n};\n')
    run(['clang',*FLAGS,'-c','tools/native/catalog_independent_source_probe_host.c','-o','build/catalog_independent_source_probe_host.obj'])
    run(['lld-link','/entry:entry','/subsystem:console','/nodefaultlib','/machine:x64','/out:build/catalog-independent-source-probe.exe','build/catalog_independent_source_probe_host.obj','build/launcher_stack.obj',*LIBS,'/usr/lib/wine/x86_64-windows/libshell32.a'])
    print({name:hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest() for name in ['catalog-independent-source-probe.dll','catalog-independent-source-probe.exe']})
    print('Built standalone native catalogue source probe DLL/host; not loaded; no page insertion.')
if __name__=='__main__':main()
