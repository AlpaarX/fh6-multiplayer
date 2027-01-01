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
EXPECTED={'bitmap-asset-probe-v5.dll':'7ef9e3e2262ff78e4a56a091845b9b477e3a8cf91277c33f6abd91c07a87d2c3','bitmap-asset-probe-v5.exe':'9a99b8c65c12e9467059c9cb0f2be3750c80e357a97508a89ccca36f5392d3cb'}
TEMP_ROOT=run_launcher.DEFAULT_PREFIX/'pfx/drive_c/users/steamuser/AppData/Local/Temp/ForteTemp.scratch/fh6mp_preview'
ASSETS={str(ROOT.parent/'Forza Horizon 6/game/media/FH6MP_Preview/f50-yellow-native.swatchbin'):'ddc4bae4ddd1c49a82bc00e5fd7b9092ba30a6c9e73f76c4f2de88026faf5cbc',str(TEMP_ROOT/'stock-control-v3.swatchbin'):'40322fe41ec34a070a8d1659b11aaa293443b8f81fad116d8e35c60d57ddb9a9',str(TEMP_ROOT/'yellow-compiled-v3.swatchbin'):'ddc4bae4ddd1c49a82bc00e5fd7b9092ba30a6c9e73f76c4f2de88026faf5cbc'}
def fields(names,kind):return [(name,kind) for name in names.split()]
class Case(c.Structure):
 _fields_=fields('uri normalized resolved',c.c_char*256)+fields('resource resource_vt texture',c.c_uint64)+fields('submitted resource_read texture_read state34 state35 pending44 bitmap_ac ready',c.c_uint32)+fields('payload_bytes ever_payload_bytes',c.c_uint64)+fields('payload_header_read ever_seen_payload resource_states_seen',c.c_uint32)+fields('width height',c.c_float)+[('bitmap_bytes',c.c_ubyte*0xC8),('resource_bytes',c.c_ubyte*256),('texture_bytes',c.c_ubyte*64),('payload_header',c.c_ubyte*128),('ever_payload_header',c.c_ubyte*128)]
class Shared(c.Structure):
 _fields_=fields('magic bytes status error',c.c_uint32)+fields('heartbeat started_ms finished_ms stage_ms stage_utc',c.c_uint64)+fields('owner_thread cleanup_thread polls created released ready_count stage inflight pending_job',c.c_uint32)+[('cases',Case*4)]
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',type=int,required=True);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed bitmap diagnostic binary differs: '+name)
 for name,digest in ASSETS.items():
  if hashlib.sha256(Path(name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed asset differs: '+name)
 before=observe(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
 if before['state']!='ready':raise SystemExit('Supported live native descriptors required; no diagnostic loaded')
 directory=Path(tempfile.mkdtemp(prefix='bitmap-asset-probe-v5-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 f=directory/'before.json';f.write_text(json.dumps(before,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'bitmap-asset-probe-v5-start','directory':str(directory),'no_ui_changes':True,'cases':['stock_png','absolute_file_stock','absolute_file_yellow','plain_temp_negative']}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/bitmap-asset-probe-v5.exe'),'--output','Z:'+str(directory/'snapshot.bin')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=45)
 text=log.read_text();print(text,end='')
 report={'client_exit':result.returncode,'diagnostic_complete':'result=COMPLETE' in text,'no_ui_changes':True,'no_save_calls':True,'asset_sha256':ASSETS}
 snapshot=directory/'snapshot.bin'
 if snapshot.exists():
  snapshot.chmod(0o600);data=snapshot.read_bytes()
  if len(data)!=c.sizeof(Shared):raise SystemExit(f'Native ABI differs:{len(data)} != {c.sizeof(Shared)}')
  v=Shared.from_buffer_copy(data)
  if v.magic!=0x42415035 or v.bytes!=len(data):raise SystemExit('Native diagnostic header differs')
  report.update({name:getattr(v,name) for name in 'status error owner_thread cleanup_thread polls created released ready_count stage inflight pending_job'.split()})
  report['cases']=[]
  for case in v.cases:
   entry={name:getattr(case,name) for name in 'resource resource_vt texture submitted resource_read texture_read state34 state35 pending44 bitmap_ac ready payload_bytes ever_payload_bytes payload_header_read ever_seen_payload resource_states_seen width height'.split()}
   entry.update({name:getattr(case,name).decode('utf-8',errors='replace') for name in ['uri','normalized','resolved']})
   entry.update({name+'_hex':bytes(getattr(case,name)).hex() for name in ['bitmap_bytes','resource_bytes','texture_bytes','payload_header','ever_payload_header']})
   report['cases'].append(entry)
  report['absolute_file_preserved']=bool(bytes(v.cases[1].normalized).startswith(b'c:\\users\\steamuser\\') and bytes(v.cases[2].normalized).startswith(b'c:\\users\\steamuser\\'))
  report['compiled_load_success']=bool(v.cases[0].ready and v.cases[1].ready and v.cases[2].ready and v.cases[2].width==670 and v.cases[2].height==376)
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600)
 print(json.dumps({'result_path':str(f),'diagnostic_complete':report['diagnostic_complete'],'compiled_load_success':report.get('compiled_load_success',False)}),flush=True)
 return 0 if report['diagnostic_complete'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
