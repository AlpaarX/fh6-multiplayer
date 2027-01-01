#!/usr/bin/env python3
"""Read-only world inspection, or an explicit bounded traffic-gate probe with restoration."""
import argparse,ctypes as C,datetime,json,math,os,signal,struct,subprocess,tempfile,time
from pathlib import Path
from watch_spawn_loading import Reader,BASE,start_ticks
ROOT=Path(__file__).resolve().parents[1]
READ=C.CFUNCTYPE(C.c_int,C.c_void_p,C.c_uint64,C.c_void_p,C.c_size_t)
WRITE=C.CFUNCTYPE(C.c_int,C.c_void_p,C.c_uint64,C.c_void_p,C.c_size_t)
class Memory(C.Structure):_fields_=[('context',C.c_void_p),('read',READ),('write',WRITE),('base',C.c_uint64)]
class Native(C.Structure):_fields_=[('owner',C.c_uint64),('field',C.c_uint64),('original',C.c_ubyte),('written',C.c_ubyte),('active',C.c_int)]
def u32(reader,address):return struct.unpack('<I',reader.read(address,4))[0]
def local_player(r):
    slots=r.q(r.q(r.q(BASE+0xa882a18)+8)+0xe8);slot=u32(r,BASE+0xaaf8328)
    if slot>=1024:raise ValueError('unsupported controller slot')
    service=r.q(slots+slot*16);begin,end,capacity=struct.unpack('<QQQ',r.read(service+0xd8,24))
    if not begin<=end<=capacity or end-begin>0x8000 or (end-begin)%8:raise ValueError('controller subscription bounds')
    for at in range(begin,end,8):
        sub=r.q(at);data=r.read(sub,0xb0)
        if struct.unpack_from('<Q',data)[0]!=BASE+0x6cf6260 or struct.unpack_from('<I',data,0xa0)[0]!=0x10e:continue
        count=struct.unpack_from('<I',data,0x44)[0]&0x3ff
        if not 0<count<=64:continue
        mappings=r.q(sub+0x38)
        for index in range(count):
            callback=r.q(mappings+index*16+8);wrapper=r.read(callback,0x68)
            q=lambda off:struct.unpack_from('<Q',wrapper,off)[0]
            if (q(0),q(0x20),q(0x28),q(0x30),q(0x60))!=(BASE+0x6c37318,BASE+0x6c37358,BASE+0x6faf328,BASE+0x4aaad70,callback+0x28):continue
            owner=r.q(callback+0x40)
            if r.q(owner)!=BASE+0x6fae4a8 or r.q(owner+0x38)!=r.q(r.q(sub+0xa8)):continue
            controller=r.q(owner+0x40);car=r.q(r.q(controller+0xf0)+0x28);physics=r.q(car+0x7740)
            if r.q(car)!=BASE+0x64a3d38 or r.q(physics)!=BASE+0x6c4b5f0:raise ValueError('local player identity')
            velocity=struct.unpack('<3f',r.read(physics-0x550,12))
            if not all(math.isfinite(v) for v in velocity):raise ValueError('invalid local velocity')
            return car,math.sqrt(sum(v*v for v in velocity))
    raise ValueError('local player not found')
def inventory(r,local):
    _,simulation=r.validate();vector=r.q(simulation+0xd0);begin,end,capacity=struct.unpack('<QQQ',r.read(vector,24))
    if not begin<=end<=capacity or end-begin>65536 or (end-begin)%8:raise ValueError('vehicle vector bounds')
    counts={};active_counts={};vehicles=[]
    for at in range(begin,end,8):
        car=r.q(at)
        if not car or r.q(car)!=BASE+0x64a3d38:continue
        info=r.q(car+0x2e0);kind=u32(r,info+0x6b4);model=u32(r,info)
        counts[str(kind)]=counts.get(str(kind),0)+1
        active=r.read(car+0x9361,1)[0]
        if active:active_counts[str(kind)]=active_counts.get(str(kind),0)+1
        vehicle={'owner':hex(car),'model':model,'kind':kind,'local':car==local,'active':active}
        physics=r.q(car+0x7740)
        if physics and r.q(physics)==BASE+0x6c4b5f0:
            vehicle['position']=struct.unpack('<3f',r.read(physics-0x530,12))
        vehicles.append(vehicle)
    return {'counts_by_kind':counts,'active_counts_by_kind':active_counts,'local_present':any(v['local'] for v in vehicles),'nonlocal_count':sum(not v['local'] for v in vehicles),'vehicles':vehicles}
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',type=int,required=True);p.add_argument('--disable-seconds',type=int,default=0);p.add_argument('--output',type=Path)
    a=p.parse_args()
    if a.disable_seconds and not 1<=a.disable_seconds<=30:p.error('disable-seconds must be 1..30')
    output=a.output or ROOT/'recordings'/('world-gate-'+datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%d-%H%M%S')+'.jsonl')
    r=Reader(a.pid);r.validate();local,speed=local_player(r);state=Native();writer=None;allowed=0
    def read(context,at,out,n):
        try:
            if start_ticks(a.pid)!=r.start:return 0
            C.memmove(out,r.read(at,n),n);return 1
        except (OSError,ValueError):return 0
    def write(context,at,data,n):
        if writer is None or not allowed or at!=allowed or n!=1:return 0
        try:
            if start_ticks(a.pid)!=r.start or C.string_at(data,n) not in (b'\0',b'\1'):return 0
            return int(os.pwrite(writer,C.string_at(data,n),at)==n)
        except OSError:return 0
    read_cb,write_cb=READ(read),WRITE(write);memory=Memory(None,read_cb,write_cb,BASE)
    with tempfile.TemporaryDirectory(prefix='fh6-world-probe-') as tmp:
        source=Path(tmp)/'probe.c';library=source.with_suffix('.so')
        source.write_text('#include "world_loading_gate.h"\nint resolve(WorldMemory *m,uint64_t *owner,unsigned char *v){return world_native_resolve(m,owner,v);}\nint disable(WorldMemory *m,WorldNative *s){return world_native_disable(m,s);}\nint restore(WorldMemory *m,WorldNative *s){return world_native_restore(m,s);}\n')
        subprocess.run(['cc','-shared','-fPIC','-O2','-I',str(ROOT/'tools/native'),str(source),'-o',str(library)],check=True,capture_output=True)
        lib=C.CDLL(str(library));lib.resolve.argtypes=[C.POINTER(Memory),C.POINTER(C.c_uint64),C.POINTER(C.c_ubyte)]
        lib.disable.argtypes=lib.restore.argtypes=[C.POINTER(Memory),C.POINTER(Native)]
        owner=C.c_uint64();enabled=C.c_ubyte()
        if not lib.resolve(C.byref(memory),C.byref(owner),C.byref(enabled)):raise RuntimeError('world native profile refused')
        allowed=owner.value+0x4483
        with output.open('x') as log:
            def emit(event,**data):
                row={'event':event,'time':time.monotonic(),**data};log.write(json.dumps(row)+'\n');log.flush();print(json.dumps({k:v for k,v in row.items() if k!='vehicles'}),flush=True)
            paused=bool(r.read(r.q(r.q(BASE+0xa82a8c0)+0x1d0)+0x38,1)[0])
            emit('preflight',paused=paused,read_only=not a.disable_seconds,pid=a.pid,game_start=r.start,local_speed_m_s=speed,gate_enabled=enabled.value,**inventory(r,local))
            if not a.disable_seconds:return 0
            if speed>=.5:raise RuntimeError('park before the bounded write probe')
            if paused:raise RuntimeError('resume the game before testing traffic behavior')
            writer=os.open(f'/proc/{a.pid}/mem',os.O_RDWR)
            def interrupted(signum,frame):raise KeyboardInterrupt('stop requested')
            signal.signal(signal.SIGTERM,interrupted)
            try:
                if not lib.disable(C.byref(memory),C.byref(state)):raise RuntimeError('native traffic gate disable refused')
                emit('gate_disabled',seconds=a.disable_seconds,original=state.original)
                deadline=time.monotonic()+a.disable_seconds
                while time.monotonic()<deadline:
                    if not lib.resolve(C.byref(memory),C.byref(owner),C.byref(enabled)) or enabled.value!=0:raise RuntimeError('traffic gate changed during trial')
                    car,current_speed=local_player(r)
                    if car!=local:raise RuntimeError('local car changed during trial')
                    paused=bool(r.read(r.q(r.q(BASE+0xa82a8c0)+0x1d0)+0x38,1)[0])
                    emit('sample_disabled',paused=paused,gate_enabled=enabled.value,local_speed_m_s=current_speed,**inventory(r,local));time.sleep(1)
            finally:
                restored=bool(lib.restore(C.byref(memory),C.byref(state)));emit('gate_restored',verified=restored)
                os.close(writer);writer=None
                if not restored:raise RuntimeError('native gate restoration needs investigation; retain report')
            for _ in range(5):emit('sample_restored',**inventory(r,local));time.sleep(1)
            emit('complete',gate_restored=True,game_alive=Path(f'/proc/{a.pid}').exists())
    os.close(r.fd);return 0
if __name__=='__main__':raise SystemExit(main())
