#!/usr/bin/env python3
"""Explicitly arm the one-shot stock-model request delivery trial for 600s.

This writes one retained module instance's vptr, then restores it on the native
UI owner. It patches no executable code; only the explicitly matched request model is replaced. No game
input is sent. Build/review the candidate before explicitly running this file.
"""
import argparse
from datetime import datetime,timezone
import re
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import run_launcher
from tools import capture_profile_code as code
from tools.observe_car_delivery_queue import Reader,locate

def preflight(pid):
    code.PLANS['car_cache_observer_identity']=(('module_update',0x19E0D30,16),)
    proof=code.capture(pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='car_cache_observer_identity')
    if proof['windows'][0]['code_hex']!='48895c2408574883ec300f2974242048':raise ValueError('Module Update code differs')
    r=Reader(pid)
    try:locate(r)
    finally:r.close()
def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--pid',type=int,required=True);parser.add_argument('--expected-source',type=int,choices=[4147],required=True);parser.add_argument('--target',type=int,choices=[342],required=True);args=parser.parse_args()
    preflight(args.pid)
    exe=ROOT/'build/car-delivery-trial.exe'
    if not exe.is_file():parser.exit(2,'Build first: python tools/build_car_delivery_trial.py\n')
    directory=Path(tempfile.mkdtemp(prefix='car-delivery-trial-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
    log=directory/'client.log';log.touch(mode=0o600)
    env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),
         'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
    runner_start=datetime.now(timezone.utc).isoformat(timespec='milliseconds')
    print(json.dumps({'runner_start_utc':runner_start,'event':'car-delivery-trial-start','directory':str(directory),'seconds':600,'code_writes':False,'model_override':True,'expected_source':args.expected_source,'target':args.target}),flush=True)
    result=None;timed_out=False
    with log.open('a') as output:
        try:result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(exe),'--expected-source',str(args.expected_source),'--target',str(args.target)],cwd=ROOT,env=env,stdout=output,stderr=subprocess.STDOUT,timeout=640)
        except subprocess.TimeoutExpired:timed_out=True
    text=log.read_text();print(text,end='')
    restored=False
    if not timed_out:
        try:preflight(args.pid);restored=True
        except (OSError,ValueError,code.CaptureError):pass
    report={'client_exit':None if result is None else result.returncode,'timed_out':timed_out,'module_vptr_restored':restored,
            'captured':'captured=1' in text,'model_override':True,'code_writes':False,'expected_source':args.expected_source,'target':args.target,
            'runner_start_utc':runner_start,'runner_end_utc':datetime.now(timezone.utc).isoformat(timespec='milliseconds'),
            'native_times':dict(re.findall(r'CACHE_TIME event=(\w+) utc=([^ ]+)',text))}
    path=directory/'result.json';path.write_text(json.dumps(report,indent=2)+'\n');path.chmod(0o600)
    print(json.dumps(report),flush=True)
    return 0 if result and result.returncode==0 and restored else 1
if __name__=='__main__':raise SystemExit(main())
