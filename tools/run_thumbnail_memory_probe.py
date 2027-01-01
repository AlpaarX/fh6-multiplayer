#!/usr/bin/env python3
"""Run exactly one independent Yellow thumbnail memory render from an independent factory-painted F50; no purchase or save."""
import argparse,hashlib,json,os,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import run_launcher
EXPECTED={'thumbnail-memory-probe.dll': 'ca8f14345530bb868df8181fb77dafe5c8a1a5f8e85b59140f11d6d5f51601cb', 'thumbnail-memory-probe.exe': '27da51d532691bc980992b966998807c9d65821892ea426606bb1046c142ce9b'}

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',required=True,type=int);a=p.parse_args()
 for name,digest in EXPECTED.items():
  if hashlib.sha256((ROOT/'build'/name).read_bytes()).hexdigest()!=digest:raise SystemExit('Reviewed thumbnail probe binary differs: '+name)
 expected_page=0
 observed={'pid':a.pid,'no_page_dependency':True}
 directory=Path(tempfile.mkdtemp(prefix='thumbnail-memory-probe-',dir=ROOT/'diagnostics'));directory.chmod(0o700)
 for name,value in [('before.json',observed)]:
  f=directory/name;f.write_text(json.dumps(value,indent=2)+'\n');f.chmod(0o600)
 log=directory/'client.log';log.touch(mode=0o600)
 env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),'STEAM_COMPAT_DATA_PATH':str(run_launcher.DEFAULT_PREFIX),'PROTON_USE_XALIA':'0','WINEDEBUG':'-all'}
 print(json.dumps({'event':'thumbnail-memory-probe-start','directory':str(directory),'no_purchase':True,'expected_page':hex(expected_page)}),flush=True)
 with log.open('a') as output:
  result=subprocess.run([str(run_launcher.DEFAULT_PROTON),'runinprefix',str(ROOT/'build/thumbnail-memory-probe.exe'),'--output','Z:'+str(directory/'thumbnail.bin')],env=env,cwd=ROOT,stdout=output,stderr=subprocess.STDOUT,timeout=60)
 text=log.read_text();print(text,end='')
 if (directory/'thumbnail.bin').exists():(directory/'thumbnail.bin').chmod(0o600)
 report={'image_path':str(directory/'thumbnail.bin'),'image_sha256':hashlib.sha256((directory/'thumbnail.bin').read_bytes()).hexdigest() if (directory/'thumbnail.bin').exists() else None,'client_exit':result.returncode,'pass':'result=PASS' in text,'no_purchase':True,'no_save_calls':True,'no_code_writes':True}
 f=directory/'result.json';f.write_text(json.dumps(report,indent=2)+'\n');f.chmod(0o600);print(json.dumps(report),flush=True)
 return 0 if report['pass'] and not result.returncode else 1
if __name__=='__main__':raise SystemExit(main())
