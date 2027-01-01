#!/usr/bin/env python3
"""Explicitly create/read/release native catalogue model342, without page insertion."""
import argparse
from datetime import datetime,timezone
import hashlib,json,os,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import run_launcher
from tools import capture_profile_code as code

def main():
 expected={'catalog-source-probe.dll':'af9931b45ac48c89afbadd8690434ac9923eb5b7ba3d752c68157ea757a749df',
           'catalog-source-probe.exe':'ae920d88a75a5dd5c6bdb1f50aa35611d6e292a3c3fe12ad14b7b2ec0012dab3'}
 for name,digest in expected.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed V3 binary identity differs: '+name)
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',type=int,required=True);a=p.parse_args()
 code.PLANS['catalog_source_probe_identity']=(('catalog_source_ctor',0x42A33B0,16),)
 proof=code.capture(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='catalog_source_probe_identity')
 if proof['windows'][0]['code_hex']!='488974241048894c2408574883ec2048':raise ValueError('Catalogue source constructor differs')
 directory=Path(tempfile.mkdtemp(prefix='catalog-source-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 code.write_report(directory/'identity.json',proof)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 started=datetime.now(timezone.utc).isoformat(timespec='milliseconds')
 print(json.dumps({'event':'catalog-source-probe-start','directory':str(directory),'page_changes':False,'code_writes':False,'target':342,'runner_start_utc':started}),flush=True)
 result=None;timed_out=False
 with log.open('a') as out:
  try:result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/catalog-source-probe.exe')],cwd=ROOT,env=env,stdout=out,stderr=subprocess.STDOUT,timeout=80)
  except subprocess.TimeoutExpired:timed_out=True
 text=log.read_text();print(text,end='')
 report={'client_exit':result.returncode if result else None,'timed_out':timed_out,'page_changes':False,'code_writes':False,'target':342,'runner_start_utc':started,'runner_end_utc':datetime.now(timezone.utc).isoformat(timespec='milliseconds'),'pass':'result=PASS' in text}
 (directory/'result.json').write_text(json.dumps(report,indent=2)+'\n');(directory/'result.json').chmod(0o600);print(json.dumps(report),flush=True)
 return 0 if report['pass'] and result and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
