#!/usr/bin/env python3
"""Rebuild native Yellow F50 appearance from model342 and factory index2 only; no page or purchase."""
import argparse,hashlib,json,os,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import run_launcher
from tools.observe_pause_properties import observe as observe_descriptors
EXPECTED={'paint-palette-probe.dll': 'e2d90702e26a255729fd5968b2d78ecf49fe6230dc63f7056f09c59778ae6257', 'paint-palette-probe.exe': '983e535e68da6aa03c980dd901e80d2c9e36c68ffbc9ec743e613f2cb6874bf7'}

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',required=True,type=int);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed paint clone probe binary differs: '+name)
 observed=observe_descriptors(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='garage-base')
 if observed['state']!='ready':raise SystemExit('Supported live native process is required; no probe loaded.')
 import zipfile
 asset=zipfile.ZipFile(ROOT.parent/'Forza Horizon 6/game/media/Cars/FER_F50_95.zip').read('ManufacturerColors.bin')
 if hashlib.sha256(asset).hexdigest()!='718c5e28f4803ca5163fb8e1cc48b044f50e7f3d7385963bad0b50b689e2773d':raise SystemExit('Reviewed native F50 palette asset differs')
 directory=Path(tempfile.mkdtemp(prefix='paint-palette-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 for name,value in [('before.json',observed)]:
  f=directory/name;f.write_text(json.dumps(value,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'paint-palette-probe-start','directory':str(directory),'no_purchase':True,'model':342,'factory_index':2,'no_page':True}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/paint-palette-probe.exe'),'--output','Z:'+str(directory/'appearance.vlrc'),'--working-output','Z:'+str(directory/'working.vlrc')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=40)
 text=log.read_text();print(text,end='')
 if (directory/'working.vlrc').exists():(directory/'working.vlrc').chmod(0o600)
 if (directory/'appearance.vlrc').exists():(directory/'appearance.vlrc').chmod(0o600)
 report={'diagnostic_only':True,'working_path':str(directory/'working.vlrc'),'working_sha256':hashlib.sha256((directory/'working.vlrc').read_bytes()).hexdigest() if (directory/'working.vlrc').exists() else None,'appearance_path':str(directory/'appearance.vlrc'),'appearance_sha256':hashlib.sha256((directory/'appearance.vlrc').read_bytes()).hexdigest() if (directory/'appearance.vlrc').exists() else None,'client_exit':result.returncode,'pass':'result=PASS' in text,'no_purchase':True,'no_save_calls':True,'no_code_writes':True}
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600);print(json.dumps(report),flush=True)
 return 0 if report['pass'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
