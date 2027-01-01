#!/usr/bin/env python3
"""Find typed bar owners through their registered callback structure, read-only.

Only pointer/vector metadata is read. Never read balances, names, saves, or scan
heap contents. The traversal starts at the singleton used by the captured bar
constructor and follows only captured registration layouts and vtable identities.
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
WRAPPERS={0x6E19140:0x40,0x6E19A80:0x40,0x6C178A0:0x78,0x6C17868:0x78}
BAR_CALLBACKS={0x6D41870,0x6D418A8}
MAX_EVENTS=8192
MAX_GROUPS=512
MAX_CALLBACKS=512
MAX_READ_BYTES=1024*1024


def locate(read,*,plan='bar',group_items=False):
    if plan not in ('bar','garage'):raise code.CaptureError('unsupported subscription metadata plan')
    if group_items and plan!='garage':raise code.CaptureError('group types require the garage plan')
    literals=(0x6D38988,0x6D38990) if plan=='bar' else (0x706D100,)
    callbacks=BAR_CALLBACKS if plan=='bar' else {0x707CEA8}
    owner_type=0x6D3B310 if plan=='bar' else 0x7043360
    owner_offset=0xF0 if plan=='bar' else 0x470
    sampled={};total=0
    def word(address):
        nonlocal total
        if address<0x10000 or address>=0x800000000000 or address&7:
            raise code.CaptureError('invalid structural address')
        if address not in sampled:
            total+=8
            if total>MAX_READ_BYTES:raise code.CaptureError('structural read bound exceeded')
            sampled[address]=read(address,8)
            if len(sampled[address])!=8:raise code.CaptureError('short structural read')
        return struct.unpack('<Q',sampled[address])[0]
    def pointer(address,nullable=False):
        value=word(address)
        if nullable and value==0:return 0
        if value<0x10000 or value>=0x800000000000 or value&7:
            raise code.CaptureError('invalid structural pointer')
        return value
    def span(address,limit,label):
        begin=pointer(address,True);end=pointer(address+8,True);capacity=pointer(address+16,True)
        if not begin and not end and not capacity:return (0,0)
        if not begin or not begin<=end<=capacity:
            raise code.CaptureError(label+': invalid bounded structural vector order')
        if (end-begin)//8>limit or (capacity-begin)//8>limit*4:
            raise code.CaptureError(label+': bounded structural vector extent exceeded')
        return begin,end
    def vector(address,limit,label):
        begin,end=span(address,limit,label)
        return [pointer(at,True) for at in range(begin,end,8)]
    singleton=pointer(BASE+0xA882A18)
    service=pointer(singleton+8)
    registry=pointer(service+0x148)
    # Only the two literal event IDs registered by the captured bar initializer.
    # Do not traverse unrelated event subscriptions or their UI object graphs.
    event_begin,event_end=span(registry+0x90,MAX_EVENTS,'event slots')
    bucket_begin,bucket_end=span(registry+0x68,131072,'event key buckets')
    mask=word(registry+0x80);head=pointer(registry+0x58)
    if mask>65535 or mask&(mask+1) or bucket_end-bucket_begin!=16*(mask+1):
        raise code.CaptureError('invalid event key bucket metadata')
    indices=set();index_padding_nonzero=0
    for literal in literals:
        key=word(BASE+literal);bucket=bucket_begin+(key&mask)*16
        first=pointer(bucket);node=pointer(bucket+8);seen=set()
        while node!=head:
            if node in seen or len(seen)>=128:raise code.CaptureError('event key chain bound/cycle')
            seen.add(node)
            if word(node+0x10)==key:
                packed_index=word(node+0x18)
                index_padding_nonzero+=bool(packed_index>>32)
                index=packed_index&0xFFFFFFFF
                if event_begin+index*8>=event_end:raise code.CaptureError('event key index outside slots')
                indices.add(index);break
            if node==first:break
            node=pointer(node+8)
    events=[pointer(event_begin+index*8,True) for index in sorted(indices)]
    owners=set();wrappers=0;groups=0;page_types=[];other_page_types=set();leaf_types=set()
    def callback(value):
        nonlocal wrappers
        seen=set()
        for _ in range(6):
            if not value:return
            if value in seen:raise code.CaptureError('callback wrapper cycle')
            seen.add(value);vtable=pointer(value)-BASE
            if vtable in callbacks:
                bar=pointer(value+8)
                if pointer(bar)!=BASE+owner_type:
                    # This callback belongs to generic pages. Follow only the
                    # exact garage page type constructed by the captured factory.
                    if plan=='garage':
                        kind=pointer(bar)
                        if BASE<=kind<BASE+code.IMAGE_SIZE:other_page_types.add(kind-BASE)
                        return
                    raise code.CaptureError('bar receiver type differs')
                handle=pointer(bar+owner_offset)
                # Generic pages embed the shared_ptr written by 2fbabb0;
                # the bar stores a pointer to that shared_ptr wrapper.
                owner=pointer(handle) if plan=='bar' else handle
                if plan=='garage':
                    control=pointer(bar+owner_offset+8)
                    if control+0x10!=owner or pointer(control)!=BASE+0x6C174B0:
                        raise code.CaptureError('garage subscription control ownership differs')
                if pointer(owner)!=BASE+0x6C16B58:
                    raise code.CaptureError('bar subscription ownership differs: owner type')
                if pointer(owner+8)!=service:
                    raise code.CaptureError('bar subscription ownership differs: service link')
                if plan=='garage' and bar not in owners:
                    # Activation/deactivation metadata, not a car/save value.
                    result={'page_type_rva':owner_type,
                            'native_active':bool((word(bar+0x3E0)>>8)&0xFF)}
                    for name,offset in (('display_collection',0x4D0),('separator_placement',0x4C8),
                                        ('groups',0x528),('selected_item',0x4C0)):
                        value=pointer(bar+offset,True);kind=pointer(value) if value else 0
                        if kind and not BASE<=kind<BASE+code.IMAGE_SIZE:
                            raise code.CaptureError('garage UI type outside supported image')
                        result[name+'_type_rva']=kind-BASE if kind else 0
                    if group_items:
                        collection=pointer(bar+0x528)
                        if pointer(collection)!=BASE+0x7023FA0 or pointer(collection+0x28)!=BASE+0x7024020:
                            raise code.CaptureError('garage group collection type differs')
                        if pointer(BASE+0x7024058)!=BASE+0x4DAC00 or pointer(BASE+0x7024068)!=BASE+0x4EB450:
                            raise code.CaptureError('garage group collection access metadata differs')
                        storage=pointer(collection+0x48)
                        count=word(storage+0x28)&0xFFFFFFFF
                        if count>128:raise code.CaptureError('garage group type observation bound exceeded')
                        kinds=set()
                        if count:
                            vector_owner=pointer(storage+0x20);items=pointer(vector_owner+0x20)
                            for i in range(min(count,8)):
                                item=pointer(items+i*8);kind=pointer(item)
                                if not BASE<=kind<BASE+code.IMAGE_SIZE:raise code.CaptureError('garage group item type outside supported image')
                                kinds.add(kind-BASE)
                        result['group_item_type_rvas']=sorted(kinds)
                        result['group_structural_count']=count
                    page_types.append(result)
                owners.add(bar);return
            offset=WRAPPERS.get(vtable)
            if offset is None:
                if plan=='garage' and 0<=vtable<code.IMAGE_SIZE:leaf_types.add(vtable)
                return
            wrappers+=1;value=pointer(value+offset,True)
        if value:raise code.CaptureError('callback wrapper depth bound exceeded')
    for event in events:
        if not event:continue
        # The bar passes a null subscription cookie. Captured 4075360 takes
        # the null-cookie branch: event+50 -> 50-byte group -> callbacks+38.
        # The separate cookie branch uses event+20 and 68-byte groups; it is
        # unrelated and is deliberately not traversed.
        for group in vector(event+0x50,MAX_GROUPS,'subscriber groups'):
            if not group:continue
            groups+=1
            for value in vector(group+0x38,MAX_CALLBACKS,'subscriber callbacks'):callback(value)
    # No pointer escapes the observer, and no object is retained from a read.
    other_type_getters={}
    if plan=='garage':
        for kind in sorted(other_page_types):
            method=pointer(BASE+kind+0x18)
            if not BASE<=method<BASE+code.IMAGE_SIZE:raise code.CaptureError('generic page type method outside supported image')
            other_type_getters[kind]=method-BASE
    stable=all(read(address,8)==data for address,data in sampled.items())
    result={'kind':'typed-bar-subscription-structure' if plan=='bar' else 'typed-garage-page-subscription-structure','read_only':True,
            'state':'unstable' if not stable else 'found' if len(owners)==1 else 'ambiguous' if owners else 'unavailable',
            'bar_owners' if plan=='bar' else 'page_owners':len(owners),'matched_event_keys':len(indices),'event_slots':len(events),'groups':groups,'typed_wrappers':wrappers,
            'bytes':2*total,'ui_values_read':False,'native_calls':False,'game_changes':False}
    result['event_index_padding_nonzero']=index_padding_nonzero
    if plan=='garage':
        result['page_types']=page_types
        result['other_page_type_rvas']=sorted(other_page_types)
        result['unfollowed_callback_type_rvas']=sorted(leaf_types)
        result['other_page_type_getters']={str(k):v for k,v in other_type_getters.items()}
    return result


def observe(pid,game,proc=Path('/proc'),*,plan='bar',group_items=False):
    if plan not in ('bar','garage','active-bar'):raise code.CaptureError('unsupported subscription metadata plan')
    # An active header adapter owns its getter slots. The untouched garage
    # descriptors still establish the exact supported process/PE/code identity;
    # this observation reads only the registered bar structure, never getters.
    descriptor_plan='pause' if plan=='bar' else 'garage-base'
    before=descriptors(pid,game,proc,plan=descriptor_plan)
    if before['state']!='ready':raise code.CaptureError('original property descriptors are not ready')
    process=proc/str(pid);started=code.start_ticks(process);fd=os.open(process/'mem',os.O_RDONLY)
    try:
        regions=code.mappings(process);deadline=time.monotonic()+15
        def read(address,size):
            if size!=8:raise code.CaptureError('structural reads must be pointer-sized')
            if time.monotonic()>deadline:raise code.CaptureError('structural observation time bound exceeded')
            if code.start_ticks(process)!=started:raise code.CaptureError('process changed')
            selected=[m for m in regions if m[0]<=address and address+size<=m[1]]
            if len(selected)!=1 or selected[0][2][:1]!=b'r':raise code.CaptureError('structural mapping unavailable')
            return code.exact_read(fd,address,size)
        result=locate(read,plan='bar' if plan=='active-bar' else plan,group_items=group_items)
        if descriptors(pid,game,proc,plan=descriptor_plan)['state']!='ready' or code.start_ticks(process)!=started:
            raise code.CaptureError('process/property identity changed')
        return result
    finally:os.close(fd)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int,required=True)
    parser.add_argument('--game',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--plan',choices=('bar','garage','active-bar'),default='bar')
    parser.add_argument('--group-item-types',action='store_true',help='garage only: bounded static types of the first eight group items')
    args=parser.parse_args()
    try:
        result=observe(args.pid,args.game,plan=args.plan,group_items=args.group_item_types)
        fd=os.open(args.output,os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600)
        with os.fdopen(fd,'w') as stream:json.dump(result,stream,indent=2);stream.write('\n')
        print(json.dumps(result));return 0
    except (OSError,ValueError) as error:
        print('Bar observer: '+str(error),file=sys.stderr);return 1


if __name__=='__main__':raise SystemExit(main())
