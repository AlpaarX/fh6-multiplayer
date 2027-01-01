#!/usr/bin/env python3
"""Read-only native-owner full/fast mount snapshot profiling; no registry/UI changes."""
import argparse
import ctypes as c
import hashlib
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
EXPECTED={'mount-snapshot-profile-probe.dll':'bae84633db58b5f3e7a3be4e95b9b4e5ed3424c4d041309329b3e2bc0121de3d','mount-snapshot-profile-probe.exe':'ec241a57cdae2339ca2307d40a6c730df77bbfed710cd676f9beef248831f5dd'}
def fields(names,kind):return [(name,kind) for name in names.split()]
class Sample(c.Structure):
 _fields_=fields('success count own prefix_count',c.c_uint32)+fields('ticks reads read_bytes sum xor_value',c.c_uint64)+[('milliseconds',c.c_double)]
class Shared(c.Structure):
 _fields_=fields('magic bytes status error',c.c_uint32)+fields('heartbeat started_ms finished_ms manager frequency callback_ticks',c.c_uint64)+fields('owner_thread invoke_thread callback_count manager_refs_before manager_refs_pinned manager_refs_before_release manager_refs_after manager_released inflight pending_job comparable',c.c_uint32)+[('full',Sample),('fast',Sample)]
def sample(value):return {name:getattr(value,name) for name,_ in Sample._fields_}
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',required=True,type=int);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed profile binary differs: '+name)
 before=observe(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
 if before['state']!='ready':raise SystemExit('Supported native descriptors required; no probe loaded')
 directory=Path(tempfile.mkdtemp(prefix='mount-snapshot-profile-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 f=directory/'before.json';f.write_text(json.dumps(before,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'mount-snapshot-profile-start','directory':str(directory),'read_only':True,'owner_callbacks':1,'samples':['full','fast']}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/mount-snapshot-profile-probe.exe'),'--output','Z:'+str(directory/'snapshot.bin')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=25)
 text=log.read_text();print(text,end='')
 report={'client_exit':result.returncode,'complete':'result=COMPLETE' in text,'read_only':True,'no_mount_or_ui_changes':True}
 snapshot=directory/'snapshot.bin'
 if snapshot.exists():
  snapshot.chmod(0o600);data=snapshot.read_bytes()
  if len(data)!=c.sizeof(Shared):raise SystemExit(f'Native report ABI differs:{len(data)} != {c.sizeof(Shared)}')
  v=Shared.from_buffer_copy(data)
  if v.magic!=0x4D505031 or v.bytes!=len(data):raise SystemExit('Native report header differs')
  report.update({name:getattr(v,name) for name in 'status error owner_thread invoke_thread callback_count manager manager_refs_before manager_refs_pinned manager_refs_before_release manager_refs_after manager_released inflight pending_job comparable frequency callback_ticks'.split()})
  report['full']=sample(v.full);report['fast']=sample(v.fast)
  report['speedup']=v.full.ticks/v.fast.ticks if v.fast.ticks else None
  report['callback_ms']=v.callback_ticks*1000/v.frequency if v.frequency else None
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600)
 print(json.dumps({'result_path':str(f),'complete':report['complete'],'speedup':report.get('speedup')}),flush=True)
 return 0 if report['complete'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
