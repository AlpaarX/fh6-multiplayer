#!/usr/bin/env python3
"""Run exactly one independent per-instance Yellow thumbnail binding from an independent factory-painted F50; no purchase or save."""
import argparse,hashlib,json,os,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import run_launcher
EXPECTED={'thumbnail-binding-probe.dll': '0875774be50bd72f870fbfceb9fd5268b2570c0639b4a51e12ecd1fab71e99c5', 'thumbnail-binding-probe.exe': 'b183926f378b19d8b1466cfb657fa911fbbeae6e0a9af6a96fcda9e1bef85c5f'}

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',required=True,type=int);a=p.parse_args()
 asset=ROOT.parent/'Forza Horizon 6/game/media/FH6MP_Preview/f50-yellow-83e4096e.webp'
 if hashlib.sha256(asset.read_bytes()).hexdigest()!='83e4096e2bd671b2443a4ca82a4085c89ff66e229737a38c0e3cc02f6c6320b6':raise SystemExit('Reviewed thumbnail asset differs')
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed thumbnail probe binary differs: '+name)
 expected_page=0
 observed={'pid':a.pid,'requires_selected_yellow_f50':True}
 directory=Path(tempfile.mkdtemp(prefix='thumbnail-binding-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 for name,value in [('before.json',observed)]:
  f=directory/name;f.write_text(json.dumps(value,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'thumbnail-binding-probe-start','directory':str(directory),'no_purchase':True,'expected_page':hex(expected_page)}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/thumbnail-binding-probe.exe'),],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=60)
 text=log.read_text();print(text,end='')
 report={'client_exit':result.returncode,'pass':'result=PASS' in text,'visual_confirmation':'separate','no_purchase':True,'no_save_calls':True,'no_native_code_writes':True}
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600);print(json.dumps(report),flush=True)
 return 0 if report['pass'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
