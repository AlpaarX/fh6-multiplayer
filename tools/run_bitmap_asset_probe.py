#!/usr/bin/env python3
"""Compare four native BitmapImageSource asset loads off-UI; never changes cards or saves."""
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
EXPECTED={'bitmap-asset-probe.dll':'661d3f21e48d8aa02ce74a6e999318e3b3e1354336eb71485f473f3b3940392a','bitmap-asset-probe.exe':'32132ce203394d0a3f88d0df2c85aeae0a13f1ac261b26ff0fce93047fbb763f'}
ASSETS={'f50-yellow-83e4096e.webp':'83e4096e2bd671b2443a4ca82a4085c89ff66e229737a38c0e3cc02f6c6320b6','f50-yellow-83e4096e.png':'dc0a966a01834759eaaaafb1a0412f11be2c4de7c1e46ed4b478c97344a1c5bb','f50-yellow-native.swatchbin':'ddc4bae4ddd1c49a82bc00e5fd7b9092ba30a6c9e73f76c4f2de88026faf5cbc'}
def fields(names,kind):return [(name,kind) for name in names.split()]
class Case(c.Structure):
 _fields_=fields('uri normalized resolved',c.c_char*256)+fields('resource resource_vt texture',c.c_uint64)+fields('submitted resource_read texture_read state34 state35 pending44 bitmap_ac ready',c.c_uint32)+[('payload_bytes',c.c_uint64),('payload_header_read',c.c_uint32)]+fields('width height',c.c_float)+[('bitmap_bytes',c.c_ubyte*0xC8),('resource_bytes',c.c_ubyte*256),('texture_bytes',c.c_ubyte*64),('payload_header',c.c_ubyte*128)]
class Shared(c.Structure):
 _fields_=fields('magic bytes status error',c.c_uint32)+fields('heartbeat started_ms finished_ms stage_ms stage_utc',c.c_uint64)+fields('owner_thread cleanup_thread polls created released ready_count stage inflight pending_job',c.c_uint32)+[('cases',Case*4)]
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',type=int,required=True);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed bitmap diagnostic binary differs: '+name)
 for name,digest in ASSETS.items():
  if hashlib.sha256((ROOT.parent/'Forza Horizon 6/game/media/FH6MP_Preview'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed asset differs: '+name)
 # Keep raw PNG as a negative compiled-asset control; no sibling swatchbin is allowed.
 if (ROOT.parent/'Forza Horizon 6/game/media/FH6MP_Preview/f50-yellow-83e4096e.swatchbin').exists():raise SystemExit('Raw PNG negative control unexpectedly has a compiled sibling')
 before=observe(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
 if before['state']!='ready':raise SystemExit('Supported live native descriptors required; no diagnostic loaded')
 directory=Path(tempfile.mkdtemp(prefix='bitmap-asset-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 f=directory/'before.json';f.write_text(json.dumps(before,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'bitmap-asset-probe-start','directory':str(directory),'no_ui_changes':True,'cases':['stock_png','raw_webp','raw_png','compiled_yellow']}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/bitmap-asset-probe.exe'),'--output','Z:'+str(directory/'snapshot.bin')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=45)
 text=log.read_text();print(text,end='')
 report={'client_exit':result.returncode,'diagnostic_complete':'result=COMPLETE' in text,'no_ui_changes':True,'no_save_calls':True,'asset_sha256':ASSETS}
 snapshot=directory/'snapshot.bin'
 if snapshot.exists():
  snapshot.chmod(0o600);data=snapshot.read_bytes()
  if len(data)!=c.sizeof(Shared):raise SystemExit(f'Native ABI differs:{len(data)} != {c.sizeof(Shared)}')
  v=Shared.from_buffer_copy(data)
  if v.magic!=0x42415031 or v.bytes!=len(data):raise SystemExit('Native diagnostic header differs')
  report.update({name:getattr(v,name) for name in 'status error owner_thread cleanup_thread polls created released ready_count stage inflight pending_job'.split()})
  report['cases']=[]
  for case in v.cases:
   entry={name:getattr(case,name) for name in 'resource resource_vt texture submitted resource_read texture_read state34 state35 pending44 bitmap_ac ready payload_bytes payload_header_read width height'.split()}
   entry.update({name:getattr(case,name).decode('utf-8',errors='replace') for name in ['uri','normalized','resolved']})
   entry.update({name+'_hex':bytes(getattr(case,name)).hex() for name in ['bitmap_bytes','resource_bytes','texture_bytes','payload_header']})
   report['cases'].append(entry)
  report['compiled_load_success']=bool(v.cases[0].ready and v.cases[3].ready and v.cases[3].width==670 and v.cases[3].height==376)
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600)
 print(json.dumps({'result_path':str(f),'diagnostic_complete':report['diagnostic_complete'],'compiled_load_success':report.get('compiled_load_success',False)}),flush=True)
 return 0 if report['diagnostic_complete'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
