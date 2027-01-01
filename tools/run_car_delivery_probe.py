#!/usr/bin/env python3
"""FAILED inline prototype: do not run against the game.

PID530200 exited after arming with zero calls; cause remains uncertain.
Retained for diagnostic evidence; no retry is authorized.

Build separately first. The game must already be running in the launcher prefix.
Natural player loading must be triggered independently by the operator.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import run_launcher
from tools import capture_profile_code as capture
EXPECTED=bytes.fromhex('4889542410534883ec5033c0488bda66894424688844246a488b84248800000048894424308b8424800000008944242844884c24204c8d4c2468e821feffff488bc34883c4505bc3')
def code(pid):
    capture.PLANS['delivery_probe_entry']=(('request_car',0x19E5C20,len(EXPECTED)),)
    report=capture.capture(pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='delivery_probe_entry')
    return bytes.fromhex(report['windows'][0]['code_hex'])
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int,required=True)
    args=parser.parse_args()
    parser.exit(2,'Inline prototype failed before any call; disabled. Use a non-code-entry alternative.\n')
    if code(args.pid)!=EXPECTED:parser.exit(2,'Exact RequestCar byte guard failed; nothing loaded.\n')
    executable=ROOT/'build/car-delivery-probe.exe'
    if not executable.is_file():parser.exit(2,'Build first: python tools/build_car_delivery_probe.py\n')
    directory=Path(tempfile.mkdtemp(prefix='delivery-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
    log=directory/'client.log';log.touch(mode=0o600)
    env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),
         'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
    print(json.dumps({'event':'delivery-probe-arm','directory':str(directory),'seconds':120,'model_override':False}),flush=True)
    timed_out=False
    with log.open('a') as output:
        try:result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(executable)],cwd=ROOT,env=env,stdout=output,stderr=subprocess.STDOUT,timeout=145)
        except subprocess.TimeoutExpired:timed_out=True;result=None
    text=log.read_text();print(text,end='')
    restored=False
    if not timed_out:
        try:restored=code(args.pid)==EXPECTED
        except (OSError,ValueError,capture.CaptureError):pass
    report={'client_exit':None if result is None else result.returncode,'timed_out':timed_out,
            'entry_restored':restored,'captured':'captured=1' in text,'model_override':False}
    path=directory/'result.json';path.write_text(json.dumps(report,indent=2)+'\n');path.chmod(0o600)
    print(json.dumps(report),flush=True)
    return 0 if result and result.returncode==0 and restored else 1
if __name__=='__main__':raise SystemExit(main())
