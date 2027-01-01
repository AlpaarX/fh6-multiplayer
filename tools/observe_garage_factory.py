#!/usr/bin/env python3
"""Read only the type/three method slots used by the captured scene factory.

Starts at fixed global A99F828, follows its object vtable, exports image RVAs.
No object fields, car records, native calls, writes or broad heap discovery.
"""
import argparse
import os
from pathlib import Path
import struct
try:
    from . import capture_profile_code as code
except ImportError:
    import capture_profile_code as code


def sample(read):
    sampled={}
    def word(at):
        if at<0x10000 or at>=0x800000000000 or at&7:raise code.CaptureError('Invalid factory metadata address')
        if at not in sampled:sampled[at]=read(at,8)
        return struct.unpack('<Q',sampled[at])[0]
    owner=word(code.BASE+0xA99F828)
    if not owner:raise code.CaptureError('Scene factory unavailable')
    table=word(owner)
    if not code.BASE<=table<=code.BASE+code.IMAGE_SIZE-24 or table&7:
        raise code.CaptureError('Scene factory type outside supported image')
    methods=[word(table+i*8) for i in range(3)]
    if any(not code.BASE<=v<code.BASE+code.IMAGE_SIZE for v in methods):
        raise code.CaptureError('Scene factory methods outside supported image')
    if any(read(at,8)!=value for at,value in sampled.items()):
        raise code.CaptureError('Scene factory metadata changed')
    return {'kind':'fixed-garage-factory-metadata','state':'stable','read_only':True,
            'type_rva':table-code.BASE,'method_rvas':[v-code.BASE for v in methods],
            'bytes':len(sampled)*16,'native_values_read':False,'native_calls':False,'game_changes':False}


def sample_methods(read):
    # Primary table spans are fixed by the captured constructors' first
    # secondary-interface vtable, excluding the preceding RTTI locator word.
    # Compare only the shared189-slot base prefix.
    tables={'base':0x70384C0,'garage':0x7043360,'buy':0x703EF20}
    sampled={};result={}
    for name,rva in tables.items():
        methods=[]
        for i in range(189):
            at=code.BASE+rva+i*8;raw=read(at,8);sampled[at]=raw
            value=struct.unpack('<Q',raw)[0]
            if value and not code.BASE<=value<code.BASE+code.IMAGE_SIZE:
                raise code.CaptureError('Scene method table outside supported image')
            methods.append(value-code.BASE if value else 0)
        result[name]=methods
    if any(read(at,8)!=raw for at,raw in sampled.items()):raise code.CaptureError('Scene method tables changed')
    return {'kind':'fixed-garage-method-tables','state':'stable','read_only':True,
            'overrides':[{'offset':i*8,'base':result['base'][i],'garage':result['garage'][i],
                          'buy':result['buy'][i]} for i in range(189)
                         if result['garage'][i]!=result['base'][i] or result['buy'][i]!=result['base'][i]],
            'bytes':len(sampled)*16,'native_values_read':False,'native_calls':False,'game_changes':False}


def sample_collection_types(read):
    # Exact types already observed on the stationary garage page. Read only
    # static image method metadata, never the selected car or collection rows.
    tables={'display':0x7031DB0,'source':0x6C2CE28,'groups':0x7023FA0,'item':0x6E25248}
    sampled={};result={}
    for name,rva in tables.items():
        slots=[]
        for offset in range(0,0x40,8):
            at=code.BASE+rva+offset;raw=read(at,8);sampled[at]=raw
            value=struct.unpack('<Q',raw)[0]
            if not code.BASE<=value<code.BASE+code.IMAGE_SIZE:
                raise code.CaptureError('Collection method outside supported image')
            slots.append(value-code.BASE)
        result[name]=slots
    if any(read(at,8)!=raw for at,raw in sampled.items()):raise code.CaptureError('Collection methods changed')
    return {'kind':'fixed-garage-collection-types','state':'stable','read_only':True,
            'method_rvas':result,'bytes':len(sampled)*16,'native_values_read':False,
            'native_calls':False,'game_changes':False}


def observe(pid,game,plan='factory'):
    if plan not in ('factory','methods','collection-types'):raise code.CaptureError('Unsupported fixed metadata plan')
    # This exact code plan contains BOTH callers proving global->object->vtable+10.
    code.capture(pid,game,plan='server_garage_flow_factories')
    process=Path('/proc')/str(pid);started=code.start_ticks(process)
    fd=os.open(process/'mem',os.O_RDONLY)
    try:
        def read(at,size):
            region=[m for m in code.mappings(process) if m[0]<=at and at+size<=m[1]]
            if len(region)!=1 or region[0][2][:1]!=b'r':raise code.CaptureError('Factory metadata mapping unavailable')
            return code.exact_read(fd,at,size)
        result={'factory':sample,'methods':sample_methods,'collection-types':sample_collection_types}[plan](read)
        code.capture(pid,game,plan='server_garage_flow_factories')
        if code.start_ticks(process)!=started:raise code.CaptureError('Process changed')
        return result
    finally:os.close(fd)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int,required=True)
    parser.add_argument('--game',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--plan',choices=('factory','methods','collection-types'),default='factory')
    args=parser.parse_args()
    try:
        result=observe(args.pid,args.game,args.plan);code.write_report(args.output,result)
        print('Scene factory metadata: '+result['state']+'; values/calls/writes=no')
    except (ValueError,OSError,struct.error):parser.exit(2,'Scene factory metadata refused; no calls or writes made.\n')


if __name__=='__main__':main()
