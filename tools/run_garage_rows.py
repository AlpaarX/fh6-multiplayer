#!/usr/bin/env python3
"""One UI-thread garage observation; exports counts, never rows or pointers.

No game input, metadata hooks, collection changes, notifications or save writes.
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
from tools.observe_pause_properties import observe


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int,required=True)
    args=parser.parse_args()
    before=observe(args.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
    if before['state']!='ready':parser.exit(2,'Garage metadata is not ready; no observer loaded.\n')
    directory=Path(tempfile.mkdtemp(prefix='garage-rows-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
    log=directory/'client.log';log.touch(mode=0o600)
    env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),
         'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
    print(json.dumps({'event':'garage-rows-start','directory':str(directory),'maximum_seconds':33,
                      'mutations':False,'game_inputs':False}),flush=True)
    with log.open('a') as output:
        result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/garage-rows.exe')],
            cwd=ROOT,env=env,stdout=output,stderr=subprocess.STDOUT,timeout=40)
    try:after=observe(args.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
    except FileNotFoundError:after={'state':'process-exited'}
    report={'client_exit':result.returncode,'before':before,'after':after}
    path=directory/'result.json';path.write_text(json.dumps(report,indent=2));path.chmod(0o600)
    print(log.read_text(),end='')
    print(json.dumps({'event':'garage-rows-complete','client_exit':result.returncode,
                      'original_descriptors':after['state']=='ready'}),flush=True)
    return 0 if result.returncode==0 and after['state']=='ready' else 1


if __name__=='__main__':raise SystemExit(main())
