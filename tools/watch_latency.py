#!/usr/bin/env python3
"""Read-only native pose/engine timeline capture; never calls into the game."""
import argparse,ctypes,json,math,os,re,struct,time
from pathlib import Path
from watch_spawn_loading import Reader,BASE,start_ticks
ROOT=Path(__file__).resolve().parents[1]

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--log',type=Path,required=True);p.add_argument('--pid',type=int,default=21375);p.add_argument('--seconds',type=int,default=20);a=p.parse_args()
 if not 1<=a.seconds<=30:p.error('seconds must be1..30')
 text=a.log.read_text();routes=re.findall(r'MODULE_ROUTE_BEGIN installed=yes owner=(0x[0-9a-f]+).*?clone=(0x[0-9a-f]+)',text)
 if not routes:raise SystemExit('No native module route in log')
 module,clone=map(lambda v:int(v,16),routes[-1]);allocation=clone-6152;command=allocation+4352
 lib=ctypes.CDLL('/tmp/fh6-latency-math.so');lib.stamp.restype=ctypes.c_uint64;lib.sample.argtypes=[ctypes.c_void_p,ctypes.c_uint64,ctypes.POINTER(ctypes.c_float)]
 r=Reader(a.pid);r.validate();start=time.monotonic();out=ROOT/'recordings'/('latency-'+time.strftime('%Y%m%d-%H%M%S')+'.jsonl')
 try:
  if r.q(module)!=clone:raise ValueError('Module callback identity changed')
  with out.open('x') as f:
   f.write(json.dumps({'event':'start','read_only':True,'log':str(a.log),'pid':a.pid,'start_ticks':r.start})+'\n');print('LATENCY_CAPTURE='+str(out),flush=True)
   while time.monotonic()-start<a.seconds:
    try:
     if start_ticks(a.pid)!=r.start or r.q(module)!=clone:raise ValueError('Process/module identity changed')
     raw=r.read(command,1072);q=lambda off:struct.unpack_from('<Q',raw,off)[0];u=lambda off:struct.unpack_from('<I',raw,off)[0]
     car=q(144);hz=q(368);now=lib.stamp()
     if u(96)!=4 or not car or not hz:raise ValueError('Remote car is not ready')
     if r.q(car)!=BASE+0x64a3d38:raise ValueError('Car identity changed')
     phys=r.q(car+0x7740)
     if r.q(phys)!=BASE+0x6c4b5f0:raise ValueError('Physics identity changed')
     frame=raw[672:800];count=struct.unpack_from('<I',frame,120)[0];times=struct.unpack_from('<3Q',frame,96)
     if count not in (1,2,3):raise ValueError('Invalid frame')
     desired=(ctypes.c_float*4)();blob=ctypes.create_string_buffer(frame);lib.sample(blob,now,desired)
     physics=struct.unpack('<3f',r.read(phys-0x530,12));cached=struct.unpack('<3f',r.read(car+0x9000,12))
     if not all(math.isfinite(x) for x in (*physics,*cached,*desired)):raise ValueError('Nonfinite pose')
     engine_at=q(1008+8)
     record={'t':time.monotonic()-start,'ticks':q(112),'poses':q(448),'pose_state':u(444),'engine_age_ms':(now-engine_at)*1000/hz if engine_at else None,'frame_count':count,'frame_times_from_now_ms':[(t-now)*1000/hz for t in times[:count]],'desired':list(desired)[:3],'physics':physics,'cached':cached,'desired_to_physics':math.dist(desired[:3],physics),'physics_to_cached':math.dist(physics,cached)}
     f.write(json.dumps(record)+'\n');f.flush()
    except (OSError,ValueError) as e:f.write(json.dumps({'event':'unavailable','reason':str(e)})+'\n');break
    time.sleep(.02)
  print('LATENCY_CAPTURE_COMPLETE',flush=True)
 finally:os.close(r.fd)
if __name__=='__main__':main()
