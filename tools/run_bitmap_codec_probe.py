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
EXPECTED={'bitmap-codec-probe-v1.dll':'d7e3357293945c627fc30d38599673166248b8d7186741839d3fd21660deb7da','bitmap-codec-probe-v1.exe':'4746ddd1fea1baac4864115f802484fb9fef3ee6938c8871ec82cb2c01269b9e'}
TEMP_ROOT=run_launcher.DEFAULT_PREFIX/'pfx/drive_c/users/steamuser/AppData/Local/Temp/ForteTemp.scratch/fh6mp_preview'
ASSETS={str(TEMP_ROOT/'yellow-compiled-v6.swatchbin'):'ddc4bae4ddd1c49a82bc00e5fd7b9092ba30a6c9e73f76c4f2de88026faf5cbc',str(TEMP_ROOT/'yellow-runtime-codec-v1.webp'):'83e4096e2bd671b2443a4ca82a4085c89ff66e229737a38c0e3cc02f6c6320b6',str(TEMP_ROOT/'yellow-runtime-codec-v1.raw'):'dc0a966a01834759eaaaafb1a0412f11be2c4de7c1e46ed4b478c97344a1c5bb'}
def fields(names,kind):return [(name,kind) for name in names.split()]
class Case(c.Structure):
 _fields_=fields('uri normalized resolved',c.c_char*256)+fields('resource resource_vt texture',c.c_uint64)+fields('submitted resource_read texture_read state34 state35 pending44 bitmap_ac ready',c.c_uint32)+fields('payload_bytes ever_payload_bytes',c.c_uint64)+fields('payload_header_read ever_seen_payload resource_states_seen',c.c_uint32)+fields('width height',c.c_float)+[('bitmap_bytes',c.c_ubyte*0xC8),('resource_bytes',c.c_ubyte*256),('texture_bytes',c.c_ubyte*64),('payload_header',c.c_ubyte*128),('ever_payload_header',c.c_ubyte*128)]
class Shared(c.Structure):
 _fields_=fields('magic bytes status error',c.c_uint32)+fields('heartbeat started_ms finished_ms stage_ms stage_utc',c.c_uint64)+fields('owner_thread cleanup_thread polls created released ready_count stage inflight pending_job',c.c_uint32)+[('cases',Case*4)]+fields('mount_checks mount_lost source_status source_ready mount_active mount_refs',c.c_uint32)
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',type=int,required=True);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed bitmap diagnostic binary differs: '+name)
 for name,digest in ASSETS.items():
  if hashlib.sha256(Path(name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed asset differs: '+name)
 before=observe(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
 if before['state']!='ready':raise SystemExit('Supported live native descriptors required; no diagnostic loaded')
 directory=Path(tempfile.mkdtemp(prefix='bitmap-codec-probe-v1-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 f=directory/'before.json';f.write_text(json.dumps(before,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'bitmap-codec-probe-v1-start','directory':str(directory),'no_ui_changes':True,'cases':['stock_png','private_compiled_control','private_webp','private_png_raw']}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/bitmap-codec-probe-v1.exe'),'--output','Z:'+str(directory/'snapshot.bin')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=45)
 text=log.read_text();print(text,end='')
 report={'client_exit':result.returncode,'diagnostic_complete':'result=COMPLETE' in text,'no_ui_changes':True,'no_save_calls':True,'asset_sha256':ASSETS}
 snapshot=directory/'snapshot.bin'
 if snapshot.exists():
  snapshot.chmod(0o600);data=snapshot.read_bytes()
  if len(data)!=c.sizeof(Shared):raise SystemExit(f'Native ABI differs:{len(data)} != {c.sizeof(Shared)}')
  v=Shared.from_buffer_copy(data)
  if v.magic!=0x42435031 or v.bytes!=len(data):raise SystemExit('Native diagnostic header differs')
  report.update({name:getattr(v,name) for name in 'status error owner_thread cleanup_thread polls created released ready_count stage inflight pending_job mount_checks mount_lost source_status source_ready mount_active mount_refs'.split()})
  report['cases']=[]
  for case in v.cases:
   entry={name:getattr(case,name) for name in 'resource resource_vt texture submitted resource_read texture_read state34 state35 pending44 bitmap_ac ready payload_bytes ever_payload_bytes payload_header_read ever_seen_payload resource_states_seen width height'.split()}
   entry.update({name:getattr(case,name).decode('utf-8',errors='replace') for name in ['uri','normalized','resolved']})
   entry.update({name+'_hex':bytes(getattr(case,name)).hex() for name in ['bitmap_bytes','resource_bytes','texture_bytes','payload_header','ever_payload_header']})
   report['cases'].append(entry)
  report['controls_ready']=bool(v.cases[0].ready and v.cases[1].ready and v.cases[1].width==670 and v.cases[1].height==376)
  report['mount_borrow_valid']=bool(v.mount_checks and not v.mount_lost and v.mount_active and v.mount_refs and v.source_ready)
  report['conclusive']=bool(report['diagnostic_complete'] and not v.error and report['controls_ready'] and report['mount_borrow_valid'])
  for name,index in [('raw_webp_ready',2),('raw_png_ready',3)]:
   report[name]=bool(v.cases[index].ready and v.cases[index].width==670 and v.cases[index].height==376) if report['conclusive'] else None
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600)
 print(json.dumps({'result_path':str(f),'diagnostic_complete':report['diagnostic_complete'],'conclusive':report.get('conclusive',False),'raw_webp_ready':report.get('raw_webp_ready'),'raw_png_ready':report.get('raw_png_ready')}),flush=True)
 return 0 if report['diagnostic_complete'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
