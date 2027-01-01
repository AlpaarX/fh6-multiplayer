#!/usr/bin/env python3
"""Run exactly one independent Yellow ColourData clone on the active F50 paint page; no purchase."""
import argparse,hashlib,json,os,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import run_launcher
from tools import observe_purchase_page as page
EXPECTED={'paint-clone-probe.dll': 'bbceeffdc94d5a9ac2e4ae7fe36ce66bd29f60e51e2f46dd04cf11637178c072', 'paint-clone-probe.exe': 'f7bf6a2cdb4dcf6583959063967067cdc553fe5e95ae38b7fe7dd43d754a596e'}

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',required=True,type=int);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed paint clone probe binary differs: '+name)
 observed=page.observe(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe')
 active=[x for x in observed.get('pages',[]) if x['active']]
 if observed['state']!='found' or len(active)!=1 or active[0]['model']!=342:raise SystemExit('One active native F50 paint page is required; no probe loaded.')
 expected_page=active[0]['address']
 directory=Path(tempfile.mkdtemp(prefix='paint-clone-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 for name,value in [('before.json',observed)]:
  f=directory/name;f.write_text(json.dumps(value,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'paint-clone-probe-start','directory':str(directory),'no_purchase':True,'expected_page':hex(expected_page)}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/paint-clone-probe.exe'),'--expected-page',str(expected_page),'--output','Z:'+str(directory/'appearance.vlrc')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=40)
 text=log.read_text();print(text,end='')
 if (directory/'appearance.vlrc').exists():(directory/'appearance.vlrc').chmod(0o600)
 report={'appearance_path':str(directory/'appearance.vlrc'),'appearance_sha256':hashlib.sha256((directory/'appearance.vlrc').read_bytes()).hexdigest() if (directory/'appearance.vlrc').exists() else None,'client_exit':result.returncode,'pass':'result=PASS' in text,'no_purchase':True,'no_save_calls':True,'no_code_writes':True}
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600);print(json.dumps(report),flush=True)
 return 0 if report['pass'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
