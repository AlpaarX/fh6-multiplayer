#!/usr/bin/env python3
"""Build a standalone native per-instance Yellow thumbnail binding probe; never loads it into the game."""
import hashlib
from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parents[1]
FLAGS=['-isystem','/usr/include/wine/windows','-isystem','/usr/include/wine/msvcrt','-I.','-Isrc','-Itools/native','--target=x86_64-w64-windows-gnu','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function','-fno-stack-protector','-fno-builtin']
LIBS=['/usr/lib/wine/x86_64-windows/libkernel32.a','/usr/lib/wine/x86_64-windows/libadvapi32.a','/usr/lib/wine/x86_64-windows/libucrtbase.a']
def run(args):subprocess.run(args,cwd=ROOT,check=True)
def main():
    run(['make' ,'-s','build/launcher_stack.obj'])
    run(['clang',*FLAGS,'-c','tools/native/thumbnail_binding_probe.c','-o','build/thumbnail_binding_probe.obj'])
    run(['lld-link','/dll','/entry:DllMain','/nodefaultlib','/machine:x64','/out:build/thumbnail-binding-probe.dll','build/thumbnail_binding_probe.obj','build/launcher_stack.obj',*LIBS])
    blob=(ROOT/'build/thumbnail-binding-probe.dll').read_bytes()
    rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
    (ROOT/'build/thumbnail_binding_probe_blob.h').write_text(f'#define THUMBNAIL_BINDING_PROBE_SHA L"{hashlib.sha256(blob).hexdigest()}"\nstatic const unsigned char thumbnail_binding_probe_blob[]={{\n'+',\n'.join(rows)+'\n};\n')
    run(['clang',*FLAGS,'-c','tools/native/thumbnail_binding_probe_host.c','-o','build/thumbnail_binding_probe_host.obj'])
    run(['lld-link','/entry:entry','/subsystem:console','/nodefaultlib','/machine:x64','/out:build/thumbnail-binding-probe.exe','build/thumbnail_binding_probe_host.obj','build/launcher_stack.obj',*LIBS,'/usr/lib/wine/x86_64-windows/libshell32.a'])
    print({name:hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest() for name in ['thumbnail-binding-probe.dll','thumbnail-binding-probe.exe']})
    print('Built standalone native per-instance Yellow thumbnail binding probe DLL/host; not loaded; no page insertion.')
if __name__=='__main__':main()
