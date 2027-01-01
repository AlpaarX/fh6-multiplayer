#!/usr/bin/env python3
"""Build a one-shot stock-model delivery trial; never loads it into the game."""
import hashlib
from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parents[1]
FLAGS=['-isystem','/usr/include/wine/windows','-isystem','/usr/include/wine/msvcrt','-I.','-Isrc','-Itools/native','--target=x86_64-w64-windows-gnu','-O2','-Wall','-Wextra','-Werror','-Wno-unused-function','-fno-stack-protector','-fno-builtin']
LIBS=['/usr/lib/wine/x86_64-windows/libkernel32.a','/usr/lib/wine/x86_64-windows/libadvapi32.a','/usr/lib/wine/x86_64-windows/libucrtbase.a']
def run(args):subprocess.run(args,cwd=ROOT,check=True)
def main():
    source=(ROOT/'src/vehicles/remote_model.c').read_text()
    prefix=source.split('/* Diagnostic motion callable',1)[0].replace('#define NATIVE_MAP_IMPLEMENTATION\n','')
    if 'spawn_prepare_remote' not in prefix or 'spawn_move_continuous' in prefix:raise ValueError('Stock preparation extraction boundary differs')
    (ROOT/'build/car_delivery_stock_prepare.c').write_text('/* Generated existing stock preparation, unchanged. */\n'+prefix)
    run(['clang',*FLAGS,'-c','build/car_delivery_stock_prepare.c','-o','build/car_delivery_stock_prepare.obj'])
    run(['make' ,'-s','build/launcher_stack.obj'])
    run(['clang',*FLAGS,'-c','tools/native/car_delivery_trial.c','-o','build/car_delivery_trial.obj'])
    run(['lld-link','/dll','/entry:DllMain','/nodefaultlib','/machine:x64','/out:build/car-delivery-trial.dll','build/car_delivery_trial.obj','build/car_delivery_stock_prepare.obj','build/launcher_stack.obj',*LIBS])
    blob=(ROOT/'build/car-delivery-trial.dll').read_bytes()
    rows=[','.join(str(x) for x in blob[i:i+24]) for i in range(0,len(blob),24)]
    (ROOT/'build/car_delivery_trial_blob.h').write_text(f'#define DELIVERY_TRIAL_SHA L"{hashlib.sha256(blob).hexdigest()}"\nstatic const unsigned char delivery_trial_blob[]={{\n'+',\n'.join(rows)+'\n};\n')
    run(['clang',*FLAGS,'-c','tools/native/car_delivery_trial_host.c','-o','build/car_delivery_trial_host.obj'])
    run(['lld-link','/entry:entry','/subsystem:console','/nodefaultlib','/machine:x64','/out:build/car-delivery-trial.exe','build/car_delivery_trial_host.obj','build/launcher_stack.obj',*LIBS,'/usr/lib/wine/x86_64-windows/libshell32.a'])
    print('Built one-shot delivery trial DLL/host; not loaded; expected4147 -> target342 only.')
if __name__=='__main__':main()
