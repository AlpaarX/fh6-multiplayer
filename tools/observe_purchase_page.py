#!/usr/bin/env python3
"""Locate only typed CarColorSelect through the captured generic page event.

Reads bounded subscription/pointer metadata; never scans heap memory or calls
native code. The private output includes the observed page address for a later
owner-thread adapter. It does not establish any purchase or delivery ABI.
"""
import argparse
import json
import os
from pathlib import Path
import struct
import sys
import time
try:
    from . import capture_profile_code as code
    from .observe_pause_properties import observe as descriptors
except ImportError:
    import capture_profile_code as code
    from observe_pause_properties import observe as descriptors

BASE=code.BASE
PAGE=0x7031328
CALLBACK=0x707CEA8
WRAPPERS={0x6E19140:0x40,0x6E19A80:0x40,0x6C178A0:0x78,0x6C17868:0x78}


def locate(read,*,callback_fields=False):
    sampled={}
    def word(at):
        if at<0x10000 or at>=0x800000000000 or at&7:
            raise code.CaptureError('unaligned/invalid structural address')
        if at not in sampled:
            if len(sampled)>=131072:raise code.CaptureError('subscription metadata read bound exceeded')
            sampled[at]=read(at,8)
            if len(sampled[at])!=8:raise code.CaptureError('short structural read')
        return struct.unpack('<Q',sampled[at])[0]
    def ptr(at,nullable=False):
        p=word(at)
        if nullable and not p:return 0
        if p<0x10000 or p>=0x800000000000 or p&7:raise code.CaptureError('invalid structural pointer')
        return p
    def span(at,limit):
        begin,end,capacity=ptr(at,True),ptr(at+8,True),ptr(at+16,True)
        if not begin and not end and not capacity:return 0,0
        if not begin or not begin<=end<=capacity or (end-begin)//8>limit or (capacity-begin)//8>limit*4:
            raise code.CaptureError('invalid bounded structural vector')
        return begin,end
    def vector(at,limit):
        begin,end=span(at,limit)
        return [ptr(i,True) for i in range(begin,end,8)]
    singleton=ptr(BASE+0xA882A18);service=ptr(singleton+8);registry=ptr(service+0x148)
    event_begin,event_end=span(registry+0x90,8192)
    bucket_begin,bucket_end=span(registry+0x68,131072)
    mask=word(registry+0x80);head=ptr(registry+0x58)
    if mask>65535 or mask&(mask+1) or bucket_end-bucket_begin!=16*(mask+1):
        raise code.CaptureError('invalid event hash metadata')
    key=word(BASE+0x706D100);bucket=bucket_begin+(key&mask)*16
    first,node=ptr(bucket),ptr(bucket+8);seen=set();event=0
    while node!=head:
        if node in seen or len(seen)>=128:raise code.CaptureError('event key chain bound/cycle')
        seen.add(node)
        if word(node+0x10)==key:
            index=word(node+0x18)&0xFFFFFFFF
            if event_begin+index*8>=event_end:raise code.CaptureError('event key outside slots')
            event=ptr(event_begin+index*8,True);break
        if node==first:break
        node=ptr(node+8)
    pages=set();callbacks=0;wrappers=0
    for group in vector(event+0x50,512) if event else []:
        if not group:continue
        for value in vector(group+0x38,512):
            followed=set()
            for _ in range(6):
                if not value:break
                if value in followed:raise code.CaptureError('callback wrapper cycle')
                followed.add(value);kind=ptr(value)-BASE
                if kind==CALLBACK:
                    callbacks+=1;page=ptr(value+8)
                    if ptr(page)!=BASE+PAGE:break
                    if ptr(BASE+PAGE+0x18)!=BASE+0x4D688B0:
                        raise code.CaptureError('CarColorSelect type getter differs')
                    owner=ptr(page+0x470);control=ptr(page+0x478)
                    if control+0x10!=owner or ptr(control)!=BASE+0x6C174B0 or ptr(owner)!=BASE+0x6C16B58 or ptr(owner+8)!=service:
                        raise code.CaptureError('page subscription ownership differs')
                    pages.add(page);break
                offset=WRAPPERS.get(kind)
                if offset is None:break
                wrappers+=1;value=ptr(value+offset,True)
            else:
                if value:raise code.CaptureError('callback wrapper depth exceeded')
    found=[]
    for page in sorted(pages):
        # Exact OnPurchaseCar4D87590 loads model+50C, two UI prices+4A0/+4A4,
        # and inhibits state+4C0==5. Read only these captured UI scalar fields;
        # never follow a save/profile owner or inspect unrelated heap contents.
        prices=word(page+0x4A0)
        found.append({'address':page,'type_rva':PAGE,'active':bool((word(page+0x3E0)>>8)&0xFF),
                      'model':word(page+0x508)>>32,'native_price_4a0':prices&0xFFFFFFFF,
                      'native_price_4a4':prices>>32,'purchase_state':word(page+0x4C0)&0xFFFFFFFF})
        if callback_fields:
            bindings=[]
            lists=[]
            # Captured301B5A0 owns primary+2C8 with60-byte nodes;301BFD0
            # owns alternate+2D8 with58-byte nodes. Both store the exact
            # std::function pointer atnode+50 and inline storage atnode+18.
            for list_offset in (0x2C8,0x2D8):
                head=ptr(page+list_offset);count=word(page+list_offset+8)
                if count>128:raise code.CaptureError('page input binding count exceeds bound')
                node=ptr(head);visited=set();previous=head;tables=set()
                while node!=head:
                    if node in visited or len(visited)>=count:raise code.CaptureError('input binding list cycle/count differs')
                    visited.add(node)
                    if ptr(node+8)!=previous:raise code.CaptureError('input binding previous link differs')
                    functor=ptr(node+0x50,True)
                    if functor:
                        table=ptr(functor)
                        if BASE<=table<BASE+code.IMAGE_SIZE:tables.add(table-BASE)
                        if table in (BASE+0x703C3F0,BASE+0x703C460):
                            if ptr(functor+8)!=page:raise code.CaptureError('Return functor owner differs')
                            bindings.append({'list_offset':list_offset,'node':node,'key':word(node+0x10)&0xFFFFFFFF,
                                             'functor':functor,'table_rva':table-BASE,'owner_matches':True,
                                             'inline':functor==node+0x18,
                                             'primary_phase_flag':bool((word(node+0x10)>>32)&0xFF) if list_offset==0x2C8 else None})
                    previous=node;node=ptr(node)
                if len(visited)!=count or ptr(head+8)!=previous:raise code.CaptureError('input binding list extent differs')
                lists.append({'offset':list_offset,'count':count,'functor_table_rvas':sorted(tables)})
            found[-1]['return_bindings']=bindings
            found[-1]['input_lists']=lists
    properties={}
    for name,descriptor,getter,label in (('credit_price',0xAB10750,0x4D6D7F0,0x6E25418),
                                         ('alternate_price',0xAB107D0,0x4D6DB50,0x6E25428)):
        actual=[word(BASE+descriptor+offset) for offset in (0,0x20,0x28,0x38,0x48)]
        expected=[BASE+value if value else 0 for value in (0x63F8CF8,getter,0,label,0xAB10C70)]
        # These exact static labels were recovered from the captured property
        # registration. No arbitrary pointer-to-string dereference is permitted.
        label_bytes=struct.pack('<QQ',word(BASE+label),word(BASE+label+8))
        text=label_bytes.split(b'\0',1)[0]
        if not text or len(text)>=16 or any(c<32 or c>126 for c in text):
            raise code.CaptureError('price property static label differs')
        properties[name]={'descriptor_rva':descriptor,'getter_slot_rva':descriptor+0x20,
                          'original_getter_rva':getter,'matching_original':actual==expected,
                          'static_label':text.decode('ascii')}
    stable=all(read(at,8)==data for at,data in sampled.items())
    return {'kind':'typed-car-color-select-page','read_only':True,
            'state':'unstable' if not stable else 'found' if len(found)==1 else 'ambiguous' if found else 'unavailable',
            'pages':found,'callback_type_rva':CALLBACK,'event_literal_rva':0x706D100,
            'matched_callbacks':callbacks,'typed_wrappers':wrappers,'bytes':16*len(sampled),'properties':properties,
            'heap_scan':False,'native_calls':False,'game_changes':False,
            'model_source':'OnPurchaseCar4D87590 page+50C; price sources page+4A0/+4A4'}


def observe(pid,game,*,callback_fields=False):
    if descriptors(pid,game,plan='garage-base')['state']!='ready':
        raise code.CaptureError('supported original descriptors not ready')
    process=Path('/proc')/str(pid);started=code.start_ticks(process);regions=code.mappings(process)
    fd=os.open(process/'mem',os.O_RDONLY);deadline=time.monotonic()+15
    try:
        def read(at,size):
            if size!=8 or time.monotonic()>deadline or code.start_ticks(process)!=started:
                raise code.CaptureError('observation bound/process changed')
            available=[m for m in regions if m[0]<=at and at+size<=m[1]]
            if len(available)!=1 or available[0][2][:1]!=b'r':raise code.CaptureError('structural mapping unavailable')
            return code.exact_read(fd,at,size)
        result=locate(read,callback_fields=callback_fields)
        if code.start_ticks(process)!=started or descriptors(pid,game,plan='garage-base')['state']!='ready':
            raise code.CaptureError('supported process identity changed')
        return result
    finally:os.close(fd)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pid',type=int,required=True);p.add_argument('--game',type=Path,required=True)
    p.add_argument('--callback-fields',action='store_true',help='bounded captured page-owned input binding lists, no heap scan')
    p.add_argument('--output',type=Path,required=True);args=p.parse_args()
    try:
        result=observe(args.pid,args.game,callback_fields=args.callback_fields)
        fd=os.open(args.output,os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600)
        with os.fdopen(fd,'w') as stream:json.dump(result,stream,indent=2);stream.write('\n')
        print(json.dumps(result));return 0
    except (OSError,ValueError) as error:
        print('Purchase page observer: '+str(error),file=sys.stderr);return 1


if __name__=='__main__':raise SystemExit(main())
