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
EXPECTED={'bitmap-asset-probe-v6.dll':'a8b3b944c7cf2c78b4044960f6b949233f25c9c006ed6d5f0f2bf22059f2dc2a','bitmap-asset-probe-v6.exe':'129de8696f39306d7c80dd5ef2be4519479d6d849ef0366cb1e3ef00f1b28bea'}
TEMP_ROOT=run_launcher.DEFAULT_PREFIX/'pfx/drive_c/users/steamuser/AppData/Local/Temp/ForteTemp.scratch/fh6mp_preview'
ASSETS={str(ROOT.parent/'Forza Horizon 6/game/media/FH6MP_Preview/f50-yellow-native.swatchbin'):'ddc4bae4ddd1c49a82bc00e5fd7b9092ba30a6c9e73f76c4f2de88026faf5cbc',str(TEMP_ROOT/'stock-control-v6.swatchbin'):'40322fe41ec34a070a8d1659b11aaa293443b8f81fad116d8e35c60d57ddb9a9',str(TEMP_ROOT/'yellow-compiled-v6.swatchbin'):'ddc4bae4ddd1c49a82bc00e5fd7b9092ba30a6c9e73f76c4f2de88026faf5cbc'}
def fields(names,kind):return [(name,kind) for name in names.split()]
class Case(c.Structure):
 _fields_=fields('uri normalized resolved',c.c_char*256)+fields('resource resource_vt texture',c.c_uint64)+fields('submitted resource_read texture_read state34 state35 pending44 bitmap_ac ready',c.c_uint32)+fields('payload_bytes ever_payload_bytes',c.c_uint64)+fields('payload_header_read ever_seen_payload resource_states_seen',c.c_uint32)+fields('width height',c.c_float)+[('bitmap_bytes',c.c_ubyte*0xC8),('resource_bytes',c.c_ubyte*256),('texture_bytes',c.c_ubyte*64),('payload_header',c.c_ubyte*128),('ever_payload_header',c.c_ubyte*128)]
class MountSnapshot(c.Structure):
 _fields_=fields('count own prefix_count',c.c_uint32)+fields('sum xor_value',c.c_uint64)
class Mount(c.Structure):
 _fields_=fields('image manager filesystem',c.c_uint64)+[('before',MountSnapshot),('during',MountSnapshot),('after',MountSnapshot)]+fields('error registered removed released refs_initial refs_mounted refs_after',c.c_uint32)+[('flags_initial',c.c_ubyte*2),('flags_after',c.c_ubyte*2)]
class Shared(c.Structure):
 _fields_=fields('magic bytes status error',c.c_uint32)+fields('heartbeat started_ms finished_ms stage_ms stage_utc',c.c_uint64)+fields('owner_thread cleanup_thread polls created released ready_count stage inflight pending_job',c.c_uint32)+[('cases',Case*4),('mount',Mount),('mount_filesystem',c.c_uint64)]+fields('mount_open mount_close manager_pinned manager_released manager_refs_before manager_refs_pinned manager_refs_mounted manager_refs_before_release manager_refs_after',c.c_uint32)
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',type=int,required=True);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed bitmap diagnostic binary differs: '+name)
 for name,digest in ASSETS.items():
  if hashlib.sha256(Path(name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed asset differs: '+name)
 before=observe(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
 if before['state']!='ready':raise SystemExit('Supported live native descriptors required; no diagnostic loaded')
 directory=Path(tempfile.mkdtemp(prefix='bitmap-asset-probe-v6-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 f=directory/'before.json';f.write_text(json.dumps(before,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'bitmap-asset-probe-v6-start','directory':str(directory),'no_ui_changes':True,'cases':['stock_png','private_mount_stock','private_mount_yellow','old_game_negative']}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/bitmap-asset-probe-v6.exe'),'--output','Z:'+str(directory/'snapshot.bin')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=45)
 text=log.read_text();print(text,end='')
 report={'client_exit':result.returncode,'diagnostic_complete':'result=COMPLETE' in text,'no_ui_changes':True,'no_save_calls':True,'asset_sha256':ASSETS}
 snapshot=directory/'snapshot.bin'
 if snapshot.exists():
  snapshot.chmod(0o600);data=snapshot.read_bytes()
  if len(data)!=c.sizeof(Shared):raise SystemExit(f'Native ABI differs:{len(data)} != {c.sizeof(Shared)}')
  v=Shared.from_buffer_copy(data)
  if v.magic!=0x42415036 or v.bytes!=len(data):raise SystemExit('Native diagnostic header differs')
  report.update({name:getattr(v,name) for name in 'status error owner_thread cleanup_thread polls created released ready_count stage inflight pending_job'.split()})
  report['mount']={name:getattr(v.mount,name) for name in 'image manager filesystem error registered removed released refs_initial refs_mounted refs_after'.split()}
  for name in ['before','during','after']:
   report['mount'][name]={field:getattr(getattr(v.mount,name),field) for field in 'count own prefix_count sum xor_value'.split()}
  for name in ['flags_initial','flags_after']:report['mount'][name]=list(getattr(v.mount,name))
  report.update({name:getattr(v,name) for name in 'mount_filesystem mount_open mount_close manager_pinned manager_released manager_refs_before manager_refs_pinned manager_refs_mounted manager_refs_before_release manager_refs_after'.split()})
  report['cases']=[]
  for case in v.cases:
   entry={name:getattr(case,name) for name in 'resource resource_vt texture submitted resource_read texture_read state34 state35 pending44 bitmap_ac ready payload_bytes ever_payload_bytes payload_header_read ever_seen_payload resource_states_seen width height'.split()}
   entry.update({name:getattr(case,name).decode('utf-8',errors='replace') for name in ['uri','normalized','resolved']})
   entry.update({name+'_hex':bytes(getattr(case,name)).hex() for name in ['bitmap_bytes','resource_bytes','texture_bytes','payload_header','ever_payload_header']})
   report['cases'].append(entry)

  report['compiled_load_success']=bool(v.cases[0].ready and v.cases[1].ready and v.cases[2].ready and v.cases[2].width==670 and v.cases[2].height==376)
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600)
 print(json.dumps({'result_path':str(f),'diagnostic_complete':report['diagnostic_complete'],'compiled_load_success':report.get('compiled_load_success',False)}),flush=True)
 return 0 if report['diagnostic_complete'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
