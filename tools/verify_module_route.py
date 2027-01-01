#!/usr/bin/env python3
"""Bounded read-only verification of the experimental callback route."""
import argparse
import json
import os
from pathlib import Path
from watch_spawn_loading import Reader, BASE

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--pid',type=int,required=True)
p.add_argument('--module',type=lambda v:int(v,0),required=True)
p.add_argument('--output',type=Path,required=True)
a=p.parse_args();r=Reader(a.pid)
try:
    _,simulation=r.validate()
    # Simulation stores a pointer to its native vehicle vector.
    vector=r.q(simulation+0xd0)
    start,end,capacity=(r.q(vector+i*8) for i in range(3))
    if not start<=end<=capacity or capacity-start>65536 or (end-start)%8:
        raise ValueError('vehicle vector changed or invalid')
    cars=[]
    for at in range(start,end,8):
        owner=r.q(at)
        if owner and r.q(owner)==BASE+0x64a3d38:
            info=r.q(owner+0x2e0)
            kind=int.from_bytes(r.read(info+0x6b4,4),'little')
            slot=int.from_bytes(r.read(info+0x304,2),'little')
            cars.append({'owner':hex(owner),'kind':kind,'slot':slot})
    proof={'pid':a.pid,'read_only':True,'module':hex(a.module),
           'module_original':r.q(a.module)==BASE+0x694ee88,
           'app_original':r.read(BASE+0x2a83760,5)==bytes.fromhex('48 89 5c 24 18'),
           'physics_original':r.read(BASE+0x31cf327,5)==bytes.fromhex('f3 0f 10 4f 24'),
           'callback_original':r.q(BASE+0x7175d30)==BASE+0x53fda10,
           'no_extra_type7_car':not any(car['kind']==7 for car in cars), 'vehicles':cars}
    a.output.write_text(json.dumps(proof,indent=2)+'\n')
    print(json.dumps({k:v for k,v in proof.items() if k!='vehicles'}))
finally:
    os.close(r.fd)
