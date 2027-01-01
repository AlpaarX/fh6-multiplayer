#!/usr/bin/env python3
"""Read the public native progression thresholds; never player XP/profile data."""
import argparse
import json
import os
from pathlib import Path
import struct
import sys
try:
    from . import capture_profile_code as code
    from .observe_pause_properties import observe as descriptors
except ImportError:
    import capture_profile_code as code
    from observe_pause_properties import observe as descriptors


def sample(read):
    sampled={}
    def get(at,size):
        value=read(at,size)
        if len(value)!=size:raise code.CaptureError('short public policy read')
        sampled[at,size]=value;return value
    begin,end=struct.unpack('<QQ',get(code.BASE+0xA810C20,16))
    if begin<0x10000 or begin&7 or end<begin or (end-begin)%80 or not 1<=(end-begin)//80<=256:
        raise code.CaptureError('invalid public prestige table: '+json.dumps({'present':bool(begin and end),
            'aligned':not bool(begin&7),'ordered':end>=begin,'stride_remainder':(end-begin)%80,
            'rows':(end-begin)//80 if end>=begin else None}))
    tiers=[];total_levels=0
    for tier_at in range(begin,end,80):
        prestige,minimum=struct.unpack('<II',get(tier_at+4,8))
        if (not tiers and (prestige or minimum)) or (tiers and (minimum<=tiers[-1]['minimum_xp'] or prestige<tiers[-1]['prestige'])):
            raise code.CaptureError('invalid ordered public tiers')
        levels,limit=struct.unpack('<QQ',get(tier_at+0x10,16))
        if levels<0x10000 or levels&7 or limit<levels or (limit-levels)%20 or not 1<=(limit-levels)//20<=8192:
            raise code.CaptureError('invalid public level table')
        rows=[];total_levels+=(limit-levels)//20
        if total_levels>16384:raise code.CaptureError('public level count bound exceeded')
        for at in range(levels,limit,20):
            level,xp=struct.unpack('<II',get(at+4,8))
            if xp<minimum or (not tiers and not rows and (level not in (0,1) or xp)) or \
               (rows and (level!=rows[-1]['level']+1 or xp<=rows[-1]['minimum_xp'])):
                raise code.CaptureError('invalid ordered public thresholds')
            rows.append({'level':level,'minimum_xp':xp})
        if tiers and minimum<=tiers[-1]['levels'][-1]['minimum_xp']:
            raise code.CaptureError('invalid next public tier threshold')
        tiers.append({'prestige':prestige,'minimum_xp':minimum,'levels':rows})
    stable=all(read(at,size)==value for (at,size),value in sampled.items())
    return {'kind':'public-native-level-policy','read_only':True,'state':'ready' if stable else 'unstable',
            'prestige':tiers[0]['prestige'],'levels':tiers[0]['levels'],
            'next_tier_xp':tiers[1]['minimum_xp'] if len(tiers)>1 else None,'tiers':tiers,
            'bytes':2*sum(size for at,size in sampled),'player_data_read':False,'native_calls':False,'game_changes':False}


def observe(pid,game):
    if descriptors(pid,game)['state']!='ready':raise code.CaptureError('original UI descriptors are not ready')
    process=Path('/proc')/str(pid);started=code.start_ticks(process);regions=code.mappings(process)
    fd=os.open(process/'mem',os.O_RDONLY)
    try:
        def read(at,size):
            if size not in (4,8,16):raise code.CaptureError('invalid public policy field size')
            selected=[m for m in regions if m[0]<=at and at+size<=m[1]]
            if len(selected)!=1 or selected[0][2][:1]!=b'r':raise code.CaptureError('public policy mapping unavailable')
            return code.exact_read(fd,at,size)
        value=sample(read)
        if descriptors(pid,game)['state']!='ready' or code.start_ticks(process)!=started:raise code.CaptureError('process changed')
        return value
    finally:os.close(fd)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int,required=True);parser.add_argument('--game',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True);args=parser.parse_args()
    try:
        value=observe(args.pid,args.game)
        fd=os.open(args.output,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
        with os.fdopen(fd,'w') as stream:json.dump(value,stream,indent=2);stream.write('\n')
        print(json.dumps({k:v for k,v in value.items() if k not in ('levels','tiers')}|
              {'tier_count':len(value['tiers']),'level_count':sum(len(t['levels']) for t in value['tiers']),
               'first_levels':value['levels'][:4],'maximum_display_level':max(r['level'] for t in value['tiers'] for r in t['levels'])}));return 0
    except (OSError,ValueError) as error:print('Public level policy: '+str(error),file=sys.stderr);return 1


if __name__=='__main__':raise SystemExit(main())
