#!/usr/bin/env python3
"""Create two unpublished native model342 sources; prove isolation, mutate only private image strings, release. No UI or save changes."""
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
EXPECTED={'catalog-independent-source-probe.dll':'9955beef73009cd03fed5e3886dbe187e16ea1e0fc1aa1512d0b65a8acbd3235','catalog-independent-source-probe.exe':'d4f16abddee43a343a646d9cf71d20e1b7d053c63790906b7668b6bfb357884a'}
def fields(names,kind):return [(name,kind) for name in names.split()]
class Cell(c.Structure):
 _fields_=fields('cell object buffer length capacity',c.c_uint64)+[('raw',c.c_ubyte*16),('object_bytes',c.c_ubyte*32),('pointed64',c.c_ubyte*64),('text',c.c_ubyte*512),('pointed64_read',c.c_uint32)]
class Table(c.Structure):
 _fields_=fields('source source_vt table table_vt schema row_array record',c.c_uint64)+fields('column_count row_count row_index model_matches',c.c_uint32)+[('column',c.c_uint32*3),('captured',c.c_uint32),('column_metadata',(c.c_ubyte*40)*3),('thumbnail',Cell*2)]
class Shared(c.Structure):
 _fields_=fields('magic bytes status error',c.c_uint32)+[('heartbeat',c.c_uint64)]+fields('source source_vt data data_vt row row_vt started_ms finished_ms',c.c_uint64)+fields('owner_thread create_thread poll_thread cleanup_thread polls ready data_count model id row_index source_pin_valid row_released source_released inflight',c.c_uint32)+fields('page page_vt provider provider_vt provider_data stage_ms stage_utc query_entered_ms query_returned_ms future future_vt future_result predicate',c.c_uint64)+fields('future_done future_valid data_reads stage page_pinned page_released query_entered query_returned pending_job current_row_index sources_released current_source_released independent alias_mask mutation_pass strings_assigned',c.c_uint32)+[('table_methods',c.c_uint64*32),('tables',Table*3),('private_after',Table)]
def cell_report(v):
 return {**{name:getattr(v,name) for name in 'cell object buffer length capacity pointed64_read'.split()},'raw_hex':bytes(v.raw).hex(),'object32_hex':bytes(v.object_bytes).hex(),'pointed64_hex':bytes(v.pointed64).hex() if v.pointed64_read else None,'text':bytes(v.text)[:v.length].decode('utf-8',errors='replace')}
def table_report(v):
 return {**{name:getattr(v,name) for name in 'source source_vt table table_vt schema row_array record column_count row_count row_index model_matches captured'.split()},'columns':list(v.column),'column_metadata_hex':[bytes(x).hex() for x in v.column_metadata],'thumbnail':[cell_report(x) for x in v.thumbnail]}
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',required=True,type=int);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed independent-source binary differs: '+name)
 asset=ROOT.parent/'Forza Horizon 6/game/media/FH6MP_Preview/f50-yellow-83e4096e.webp'
 if hashlib.sha256(asset.read_bytes()).hexdigest()!='83e4096e2bd671b2443a4ca82a4085c89ff66e229737a38c0e3cc02f6c6320b6':raise SystemExit('Reviewed image asset differs')
 before=observe(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
 if before['state']!='ready':raise SystemExit('Supported live native descriptors are required; no probe loaded')
 directory=Path(tempfile.mkdtemp(prefix='catalog-independent-source-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 f=directory/'before.json';f.write_text(json.dumps(before,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'catalog-independent-source-probe-start','directory':str(directory),'query':'Garage.ModelId=342','new_sources':2,'no_ui_changes':True,'mutates_only_unpublished_private_strings':True}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/catalog-independent-source-probe.exe'),'--output','Z:'+str(directory/'snapshot.bin')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=60)
 text=log.read_text();print(text,end='')
 report={'client_exit':result.returncode,'pass':'result=PASS' in text,'no_ui_changes':True,'no_sql_writes':True,'no_save_calls':True}
 snapshot=directory/'snapshot.bin'
 if snapshot.exists():
  snapshot.chmod(0o600);blob=snapshot.read_bytes()
  if len(blob)!=c.sizeof(Shared):raise SystemExit(f'Native report ABI differs: {len(blob)} != {c.sizeof(Shared)}')
  v=Shared.from_buffer_copy(blob)
  if v.magic!=0x43495031 or v.bytes!=len(blob):raise SystemExit('Native report header differs')
  report.update({name:getattr(v,name) for name in 'status error stage polls owner_thread cleanup_thread query_entered query_returned independent alias_mask mutation_pass strings_assigned sources_released current_source_released row_released page_released inflight pending_job'.split()})
  report['table_methods_rva']=[hex(x) for x in v.table_methods]
  report['tables']=[table_report(x) for x in v.tables];report['private_after']=table_report(v.private_after)
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600)
 print(json.dumps({'result_path':str(f),'pass':report['pass'],'client_exit':result.returncode}),flush=True)
 return 0 if report['pass'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
