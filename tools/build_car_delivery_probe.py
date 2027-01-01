#!/usr/bin/env python3
"""Build the failed inline prototype for analysis; never load/retry it."""
import hashlib
from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parents[1]
FLAGS=['-isystem','/usr/include/wine/windows','-isystem','/usr/include/wine/msvcrt','-I.','-Isrc','-Itools/native','--target=x86_64-w64-windows-gnu','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function','-fno-stack-protector','-fno-builtin']
LIBS=['/usr/lib/wine/x86_64-windows/libkernel32.a','/usr/lib/wine/x86_64-windows/libadvapi32.a','/usr/lib/wine/x86_64-windows/libucrtbase.a']
def run(args):subprocess.run(args,cwd=ROOT,check=True)
def main():
    run(['make','-s','build/launcher_stack.obj','build/mh_buffer.obj','build/mh_hook.obj','build/mh_trampoline.obj','build/mh_hde64.obj'])
    run(['clang',*FLAGS,'-c','tools/native/car_delivery_probe.c','-o','build/car_delivery_probe.obj'])
    run(['lld-link','/dll','/entry:DllMain','/nodefaultlib','/machine:x64','/out:build/car-delivery-probe.dll','build/car_delivery_probe.obj','build/launcher_stack.obj',*[f'build/mh_{x}.obj' for x in ('buffer','hook','trampoline','hde64')],*LIBS])
    blob=(ROOT/'build/car-delivery-probe.dll').read_bytes()
    rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
    (ROOT/'build/car_delivery_probe_blob.h').write_text(f'#define DELIVERY_PROBE_SHA L"{hashlib.sha256(blob).hexdigest()}"\nstatic const unsigned char delivery_probe_blob[]={{\n'+',\n'.join(rows)+'\n};\n')
    run(['clang',*FLAGS,'-c','tools/native/car_delivery_probe_host.c','-o','build/car_delivery_probe_host.obj'])
    run(['lld-link','/entry:entry','/subsystem:console','/nodefaultlib','/machine:x64','/out:build/car-delivery-probe.exe','build/car_delivery_probe_host.obj','build/launcher_stack.obj',*LIBS])
    print('Built FAILED inline prototype for analysis only; not loaded; do not retry.')
if __name__=='__main__':main()
