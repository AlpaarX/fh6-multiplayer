#!/usr/bin/env python3
"""Observe a managed presentation trial through an O_RDONLY process handle.

No native calls, debugger, suspension, or game-memory writes. Samples are host
observations, not atomic physics snapshots; concurrent unload may end capture.
Addresses are resolved from this trial's own native preflight/readiness log.
"""
import argparse
import datetime
import json
import math
import os
from pathlib import Path
import re
import struct
import time

from watch_spawn_loading import BASE, Reader, start_ticks
from watch_audio_state import synth_snapshot, validate_synth_layout, backend_snapshot


def audio_observation(reader, owner, synth_override, instance_override):
    try:
        result=synth_snapshot(reader, owner, synth_override)
        result['backend']=backend_snapshot(reader, owner, instance_override)
        return result
    except (OSError, ValueError) as error:
        return {'unavailable': str(error)}


def car_snapshot(reader,owner,synth_override=0,instance_override=0):
    if reader.q(owner)!=BASE+0x64a3d38:
        raise ValueError('vehicle identity changed')
    physics=reader.q(owner+0x7740)
    if reader.q(physics)!=BASE+0x6c4b5f0:
        raise ValueError('physics identity changed')
    if struct.unpack('<I',reader.read(physics+0x6810,4))[0]!=4:
        raise ValueError('diagnostic requires four wheels')
    scalar=lambda offset:struct.unpack('<f',reader.read(physics+offset,4))[0]
    rpm=scalar(0x1b0)*9.54929658551372
    steer=scalar(0x21a8)
    phase=[scalar(0x253c+i*0xac0) for i in range(4)]
    speed=[scalar(0x2540+i*0xac0) for i in range(4)]
    velocity=struct.unpack('<3f',reader.read(physics-0x550,12))
    if not all(math.isfinite(v) for v in [rpm,steer,*phase,*speed,*velocity]):
        raise ValueError('non-finite observation')
    if reader.q(owner+0x7740)!=physics or reader.q(owner)!=BASE+0x64a3d38:
        raise ValueError('vehicle changed during sample')
    return {'engine_rpm':rpm,
            'native_detailed_engine_rpm':max(0.0,min(scalar(0x24c),scalar(0x1b0)))*9.54929658551372+scalar(0x15c)*9.54929658551372,
            'steering_radians':steer,'phase':phase,
            'angular_speed':speed,'velocity':velocity,
            'engine_flag_9278':reader.read(owner+0x9278,1)[0],
            'audio_state_8228':hex(reader.q(owner+0x8228)),
            'audio_interface_8238':hex(reader.q(owner+0x8238)),
            'native_synth':audio_observation(reader,owner,synth_override,instance_override),
            'wrapper_98a8':hex(reader.q(owner+0x98a8))}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int,required=True)
    parser.add_argument('--log',type=Path,required=True)
    parser.add_argument('--seconds',type=float,default=35)
    parser.add_argument('--output',type=Path)
    parser.add_argument('--multi-session',action='store_true',help='observe successive model/rejoin lifetimes within the bounded capture')
    args=parser.parse_args()
    if not math.isfinite(args.seconds) or not 0<args.seconds<=120:
        parser.error('--seconds must be in (0,120]')
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%d-%H%M%S-%f')
    path=args.output or args.log.with_name(f'{args.log.stem}-presentation-watch-{stamp}.jsonl')
    reader=Reader(args.pid)
    try:
        reader.validate()
        validate_synth_layout(reader)
        with path.open('x') as out:
            emit=lambda record:out.write(json.dumps(record,allow_nan=False)+'\n')
            emit({'event':'start','read_only':True,'pid':args.pid,
                  'start_ticks':reader.start,'log':str(args.log)})
            print(f'PRESENTATION_WATCH={path}',flush=True)
            waiting=time.monotonic();start=None;samples=0
            while True:
                if start_ticks(args.pid)!=reader.start:
                    raise ValueError('process identity changed')
                if start is not None and time.monotonic()-start>=args.seconds:break
                log=args.log.read_text() if args.log.exists() else ''
                if args.multi_session:
                    marker=log.rfind('SPAWN_PREFLIGHT player=')
                    log=log[marker:] if marker>=0 else ''
                if 'NETWORK_MOTION_RESULT' in log or 'SPAWN_RESULT' in log:
                    if not args.multi_session:break
                    time.sleep(.05);continue
                source=re.search(r'SPAWN_PREFLIGHT player=(0x[0-9a-f]+)',log)
                proxy=re.search(r'SPAWN_READY verified=yes owner=(0x[0-9a-f]+)',log)
                if source and proxy:
                    if start is None:start=time.monotonic()
                    if time.monotonic()-start>=args.seconds:break
                    private=re.findall(r'private_owner=(0x[0-9a-f]+) private_synth=(0x[0-9a-f]+) private_interface=(0x[0-9a-f]+)',log)
                    synth_override=instance_override=0
                    if private and int(private[-1][0],16)==int(proxy[1],16):
                        synth_override=int(private[-1][1],16)
                        instance_override=int(private[-1][2],16)
                    before=time.monotonic()
                    try:
                        sample={'event':'sample','elapsed':before-start,
                                'source_owner':source[1],'proxy_owner':proxy[1],
                                'source':car_snapshot(reader,int(source[1],16)),
                                'proxy':car_snapshot(reader,int(proxy[1],16),synth_override,instance_override)}
                        sample['read_seconds']=time.monotonic()-before
                        emit(sample);out.flush();samples+=1
                    except (OSError,ValueError) as error:
                        emit({'event':'unavailable','reason':str(error)})
                        if not args.multi_session:break
                elif time.monotonic()-waiting>120:
                    emit({'event':'readiness_timeout'});break
                time.sleep(.05)
            emit({'event':'end','samples':samples})
            print(f'PRESENTATION_WATCH_COMPLETE samples={samples}',flush=True)
            return 0 if samples else 1
    finally:
        os.close(reader.fd)


if __name__=='__main__':
    raise SystemExit(main())
