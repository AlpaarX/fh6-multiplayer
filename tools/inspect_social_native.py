#!/usr/bin/env python3
"""Offline social/HUD analysis from bounded read-only captures. Never executes target code."""
import argparse,bisect,os,struct,subprocess
from pathlib import Path
from watch_spawn_loading import Reader,BASE
CACHE=Path('/tmp')
ROOT=Path(__file__).resolve().parents[1]
def snapshot(pid):
 r=Reader(pid)
 try:
  r.validate()
  for name,start,size in (('rdata',0x639c000,0x2b735b0),('pdata',0xac00000,0x4bf3fc)):
   data=bytearray()
   for off in range(0,size,0x10000):data+=r.read(BASE+start+off,min(0x10000,size-off))
   (CACHE/f'fh6-social-{name}.bin').write_bytes(data)
 finally:os.close(r.fd)
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--snapshot',type=int);p.add_argument('addresses',nargs='*');a=p.parse_args()
 if a.snapshot:snapshot(a.snapshot)
 if not a.addresses:return
 pdata=(CACHE/'fh6-social-pdata.bin').read_bytes();text=(CACHE/'fh6-social-text.bin').read_bytes()
 funcs=[x for x in struct.iter_unpack('<III',pdata) if 0<x[0]<x[1]<0x639c000];starts=[x[0] for x in funcs]
 out=ROOT/'diagnostics/social';out.mkdir(parents=True,exist_ok=True)
 for value in a.addresses:
  address=int(value,16);i=bisect.bisect_right(starts,address)-1
  if i<0 or funcs[i][1]<=address:begin,end,unwind=address,address+128,0
  else:begin,end,unwind=funcs[i]
  blob=out/f'native-{begin:x}.bin';blob.write_bytes(text[begin-0x1000:end-0x1000])
  asm=subprocess.check_output(['objdump','-D','-b','binary','-m','i386:x86-64','-M','intel',f'--adjust-vma={BASE+begin:#x}',str(blob)],text=True)
  (out/f'native-{begin:x}.asm').write_text(asm);print(f'{value}: function {begin:x}..{end:x}, {end-begin} bytes -> '+str(out/f'native-{begin:x}.asm'))
if __name__=='__main__':main()
