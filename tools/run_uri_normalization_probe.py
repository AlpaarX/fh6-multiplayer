#!/usr/bin/env python3
"""Native URI grammar diagnostic only: no bitmap, asset I/O, UI or save changes."""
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
EXPECTED={'uri-normalization-probe.dll':'e8a19e622a1e6f43abe28d77a9207d449387395925536937425a9a5b918b3025','uri-normalization-probe.exe':'b728a6afefc39fe3bf7e10ae77dd8e129f7e354de3f265e1aacb749c89e22433'}
def fields(names,kind):return [(name,kind) for name in names.split()]
class Case(c.Structure):
 _fields_=[('input',c.c_char*256),('normalized',c.c_char*512)]+fields('uri_vt out_vt',c.c_uint64)+fields('normalized_read virtual_temp',c.c_uint32)+[('uri_bytes',c.c_ubyte*0x48)]
class Shared(c.Structure):
 _fields_=fields('magic bytes status error',c.c_uint32)+fields('heartbeat started_ms finished_ms stage_ms stage_utc',c.c_uint64)+fields('owner_thread cleanup_thread created released normalized virtual_temp_cases stage inflight pending_job',c.c_uint32)+[('cases',Case*9)]
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',required=True,type=int);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed URI diagnostic binary differs: '+name)
 before=observe(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
 if before['state']!='ready':raise SystemExit('Supported native descriptors required; no probe loaded')
 directory=Path(tempfile.mkdtemp(prefix='uri-normalization-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 f=directory/'before.json';f.write_text(json.dumps(before,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'uri-normalization-probe-start','directory':str(directory),'no_asset_loads':True,'no_ui_changes':True,'cases':9}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/uri-normalization-probe.exe'),'--output','Z:'+str(directory/'snapshot.bin')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=25)
 text=log.read_text();print(text,end='')
 report={'client_exit':result.returncode,'diagnostic_complete':'result=COMPLETE' in text,'no_asset_loads':True,'no_ui_changes':True}
 snapshot=directory/'snapshot.bin'
 if snapshot.exists():
  snapshot.chmod(0o600);blob=snapshot.read_bytes()
  if len(blob)!=c.sizeof(Shared):raise SystemExit(f'Native URI report ABI differs: {len(blob)} != {c.sizeof(Shared)}')
  v=Shared.from_buffer_copy(blob)
  if v.magic!=0x554E5031 or v.bytes!=len(blob):raise SystemExit('Native URI report header differs')
  report.update({name:getattr(v,name) for name in 'status error owner_thread cleanup_thread created released normalized virtual_temp_cases stage inflight pending_job'.split()})
  report['cases']=[{'input':x.input.decode('utf-8',errors='replace'),'normalized':x.normalized.decode('utf-8',errors='replace'),'uri_vt':hex(x.uri_vt),'out_vt':hex(x.out_vt),'normalized_read':x.normalized_read,'virtual_temp':x.virtual_temp,'uri_flags_40':hex(int.from_bytes(bytes(x.uri_bytes)[0x40:0x44],'little')),'uri_bytes_hex':bytes(x.uri_bytes).hex()} for x in v.cases]
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600)
 print(json.dumps({'result_path':str(f),'diagnostic_complete':report['diagnostic_complete'],'virtual_temp_cases':report.get('virtual_temp_cases',0)}),flush=True)
 return 0 if report['diagnostic_complete'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
