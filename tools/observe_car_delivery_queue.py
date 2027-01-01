#!/usr/bin/env python3
"""Read-only bounded CarCacheModule request-queue observer. Never injects/calls native code.

The exact module is reached through the registered component slot, never a heap
scan. Concurrently changing snapshots are discarded. Only model/request metadata
is recorded; no profile, inventory, save, or customization payload is read.
"""
import argparse
import json
import os
from pathlib import Path
import struct
import sys
import time
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from tools import capture_profile_code as code
MODULE_VT=0x693C1B8
REQUEST_VT=0x693FD40
MAX_BYTES=16*1024*1024
class NotReady(ValueError):pass
class Reader:
    def __init__(self,pid):
        self.pid=pid;self.process=Path('/proc')/str(pid);self.started=code.start_ticks(self.process)
        self.fd=os.open(self.process/'mem',os.O_RDONLY);self.total=0
    def read(self,a,n):
        if not 0x10000<=a<0x800000000000 or not 0<n<=256:raise NotReady('Invalid bounded address')
        self.total+=n
        if self.total>MAX_BYTES:raise NotReady('Read budget exhausted')
        b=os.pread(self.fd,n,a)
        if len(b)!=n:raise NotReady('Short structural read')
        return b
    def q(self,a):return struct.unpack('<Q',self.read(a,8))[0]
    def u(self,a):return struct.unpack('<I',self.read(a,4))[0]
    def stable_process(self):return code.start_ticks(self.process)==self.started and code.is_game(self.process)
    def close(self):os.close(self.fd)
def locate(r):
    B=code.BASE;root=r.q(B+0xA882A18);context=r.q(root+8)
    if r.q(context)!=B+0x6E100A0:raise NotReady('Global component context type differs')
    index=r.u(B+0xA812D90)
    if index>=1024:raise NotReady('CarCacheModule component index unavailable')
    pairs=r.q(context+0xE8);module=r.q(pairs+index*16)
    if r.q(module)!=B+MODULE_VT:raise NotReady('CarCacheModule type unavailable')
    col=r.q(B+MODULE_VT-8)
    if col!=B+0x7BC20E8:raise NotReady('Module RTTI locator differs')
    fields=struct.unpack('<6I',r.read(col,24))
    if fields!=(1,0,0,0x9A39EC0,0x7BC2110,0x7BC20E8):raise NotReady('Module RTTI identity differs')
    typename=r.read(B+fields[3]+16,32).split(b'\0',1)[0]
    if typename.strip()!=b'136859132908815':raise NotReady('Module RTTI typename differs')
    if r.q(root+8)!=context or r.q(context+0xE8)!=pairs or r.q(pairs+index*16)!=module:
        raise NotReady('Component locator changed')
    return module,index

def snapshot(r,include_active=False):
    B=code.BASE;module,index=locate(r)
    result=[];total_queue=0;shapes=[];links=[]
    def observe_request(at,source,group_offset):
        request=r.q(at)
        if not request or r.q(request)!=B+REQUEST_VT:return
        parameters=r.q(request+0x10)
        mode=r.read(request+0x28,1)[0];group=r.u(request+0x2C)
        if mode!=3 or group!=0:return
        model=r.u(parameters);kind=r.u(parameters+0x6B4);status=r.u(request+0x50)
        owner=r.u(B+0xA96EEAC)
        if (r.q(at)!=request or r.q(request)!=B+REQUEST_VT or r.q(request+0x10)!=parameters or
            r.u(parameters)!=model or r.u(parameters+0x6B4)!=kind):raise NotReady('Request changed during sample')
        result.append({'source':source,'manager':hex(module),'manager_vt_rva':hex(MODULE_VT),'component_index':index,
                       'cache_group_offset':hex(group_offset),'request':hex(request),
                       'request_vt_rva':hex(REQUEST_VT),'parameters':hex(parameters),
                       'model':model,'request_type':kind,'mode':mode,'group':group,'status':status,'native_owner_thread':owner})
    for group_offset in (0xC0,0x148,0x1D0):
        # RequestCar selects embedded CarCacheGroup before19DFB20 adds+60.
        vector=module+group_offset+0x60
        raw=r.read(vector,24);begin,end,cap=struct.unpack('<3Q',raw)
        if (begin|end|cap)&7 or not begin<=end<=cap or cap-begin>64*8 or end-begin>32*8:
            raise NotReady('Request vector outside bound')
        if not begin and (end or cap):raise NotReady('Invalid null request vector')
        shapes.append((vector,raw));total_queue+=(end-begin)//8
        for at in range(begin,end,8):observe_request(at,'pending',group_offset)
        if include_active:
            link=module+group_offset+0x40;wrapper=r.q(link);links.append((link,wrapper))
            raw=r.read(wrapper,16);begin,end=struct.unpack('<2Q',raw)
            if (begin|end)&7 or end<begin or (end-begin)%0x730 or end-begin>64*0x730:
                raise NotReady('Active cache-slot vector outside bound')
            shapes.append((wrapper,raw))
            for slot in range(begin,end,0x730):observe_request(slot+0x6E8,'active-slot',group_offset)
    if (any(r.read(v,len(raw))!=raw for v,raw in shapes) or any(r.q(at)!=value for at,value in links) or
        r.q(module)!=B+MODULE_VT):raise NotReady('Request vector changed during sample')
    again,_=locate(r)
    if again!=module:raise NotReady('Module lifetime changed')
    return result,total_queue

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pid',type=int,required=True);p.add_argument('--seconds',type=int,default=60)
    p.add_argument('--interval-ms',type=int,default=10);p.add_argument('--output',type=Path,required=True)
    p.add_argument('--once',action='store_true');p.add_argument('--include-active-slots',action='store_true');a=p.parse_args()
    if not 1<=a.seconds<=120 or not 5<=a.interval_ms<=100:p.error('seconds1..120, interval5..100ms required')
    # Validated exact executable SHA/PE identity and a named bounded code window.
    code.PLANS['delivery_queue_identity']=(('car_cache_update',0x19E0D30,16),)
    identity=code.capture(a.pid,ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe',plan='delivery_queue_identity')
    if identity['windows'][0]['code_hex']!='48895c2408574883ec300f2974242048':
        p.exit(2,'CarCacheModule code guard differs; no observation started.\n')
    r=Reader(a.pid);began=time.monotonic();deadline=began+a.seconds;seen=set();rows=[];samples=unstable=0;max_queue=0
    try:
        module,index=locate(r)
        print(json.dumps({'event':'delivery-queue-ready','read_only':True,'pid':a.pid,'manager_vt_rva':hex(MODULE_VT),
                          'component_index':index,'seconds':a.seconds,'interval_ms':a.interval_ms,'include_active_slots':a.include_active_slots}),flush=True)
        while time.monotonic()<deadline:
            if not r.stable_process():raise NotReady('Game process changed')
            try:
                found,size=snapshot(r,a.include_active_slots);samples+=1;max_queue=max(max_queue,size)
                for row in found:
                    key=(row['source'],row['request'],row['parameters'],row['model'],row['request_type'])
                    if key in seen:continue
                    seen.add(key);row['elapsed_ms']=round((time.monotonic()-began)*1000);rows.append(row)
                    print(json.dumps({'event':'delivery-request-observed',**row}),flush=True)
            except (NotReady,OSError):unstable+=1
            if a.once:break
            time.sleep(a.interval_ms/1000)
    finally:
        report={'read_only':True,'pid':a.pid,'samples':samples,'unstable_samples':unstable,'max_queue':max_queue,
                'read_bytes':r.total,'requests':rows,'elapsed_ms':round((time.monotonic()-began)*1000)}
        r.close();a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+'\n');a.output.chmod(0o600)
        print(json.dumps({'event':'delivery-queue-finished','samples':samples,'unstable_samples':unstable,'requests':len(rows),'read_bytes':report['read_bytes']}),flush=True)
    return 0
if __name__=='__main__':raise SystemExit(main())
