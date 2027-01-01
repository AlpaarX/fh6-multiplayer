#!/usr/bin/env python3
"""Build a standalone native mounted raw-image codec probe; never loads it into the game."""
import hashlib
from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parents[1]
FLAGS=['-isystem','/usr/include/wine/windows','-isystem','/usr/include/wine/msvcrt','-I.','-Isrc','-Itools/native','--target=x86_64-w64-windows-gnu','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function','-fno-stack-protector','-fno-builtin']
LIBS=['/usr/lib/wine/x86_64-windows/libkernel32.a','/usr/lib/wine/x86_64-windows/libadvapi32.a','/usr/lib/wine/x86_64-windows/libucrtbase.a']
def run(args):subprocess.run(args,cwd=ROOT,check=True)
def main():
    run(['make' ,'-s','build/launcher_stack.obj'])
    run(['clang',*FLAGS,'-c','tools/native/bitmap_codec_probe.c','-o','build/bitmap_codec_probe.obj'])
    run(['lld-link','/dll','/entry:DllMain','/nodefaultlib','/machine:x64','/out:build/bitmap-codec-probe-v1.dll','build/bitmap_codec_probe.obj','build/launcher_stack.obj',*LIBS])
    blob=(ROOT/'build/bitmap-codec-probe-v1.dll').read_bytes()
    rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
    (ROOT/'build/bitmap_codec_probe_blob.h').write_text(f'#define BITMAP_ASSET_SHA L"{hashlib.sha256(blob).hexdigest()}"\nstatic const unsigned char bitmap_codec_probe_blob[]={{\n'+',\n'.join(rows)+'\n};\n')
    run(['clang',*FLAGS,'-c','tools/native/bitmap_codec_probe_host.c','-o','build/bitmap_codec_probe_host.obj'])
    run(['lld-link','/entry:entry','/subsystem:console','/nodefaultlib','/machine:x64','/out:build/bitmap-codec-probe-v1.exe','build/bitmap_codec_probe_host.obj','build/launcher_stack.obj',*LIBS,'/usr/lib/wine/x86_64-windows/libshell32.a'])
    print({name:hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest() for name in ['bitmap-codec-probe-v1.dll','bitmap-codec-probe-v1.exe']})
    print('Built mounted codec diagnostic DLL/host; no private mount edits and not run.')
if __name__=='__main__':main()
