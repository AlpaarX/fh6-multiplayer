#!/usr/bin/env python3
"""Deterministic 216 km/h receiver test; no game, sockets, or synchronized clocks."""
import argparse
import ctypes as C
import json
import math
from pathlib import Path
import statistics
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tests.test_pose_smoothing import SmoothingTests, F, IDENTITY

ROOT=Path(__file__).resolve().parents[1]


def simulate(timed=False, scenario='jitter', seconds=20, speed=60., library=None):
    lib=library or SmoothingTests.lib
    turning=scenario.startswith('turning')
    turn_rate=.4 if turning else 0.
    buffer=lib.new_buffer(1_000_000)
    # Sample times and arrival times are independent. Three queued packets can
    # reach the receiver in one poll; obsolete/reordered sequences are rejected.
    delays=(1000,19000,3000,27000,2000,11000,4000,23000)
    packets=[]
    for i in range(seconds*20):
        source=i*50_000
        arrival=source+delays[i%len(delays)]
        if scenario in ('batch','turning-batch') and i%20 in (8,9,10):
            arrival=(i//20*20+10)*50_000+4000
        if scenario in ('loss','turning-loss') and i%17 in (4,5):continue
        packets.append((1_000_000+arrival,i,source))
    packets.sort()
    cursor=0;last=-1;errors=[];steps=[];previous=None
    try:
        for now in range(1_000_000,1_000_000+seconds*1_000_000,16667):
            batch=[]
            while cursor<len(packets) and packets[cursor][0]<=now:
                arrival,sequence,source=packets[cursor];cursor+=1
                if sequence<=last:continue
                last=sequence;batch.append((arrival,source))
            for arrival,source in batch if timed else batch[-1:]:
                t=source/1_000_000;yaw=turn_rate*t
                xyz=(speed/turn_rate*math.sin(yaw),10,speed/turn_rate*(1-math.cos(yaw))) if turning else (speed*t,10,0)
                p=(F*3)(*xyz)
                r=(F*12)(math.cos(yaw),0,-math.sin(yaw),0,0,1,0,0,math.sin(yaw),0,math.cos(yaw),0)
                if timed:lib.push_timed(buffer,now,9_000_000_000+source,p,r)
                else:lib.push(buffer,now,p,r)  # Current net_poll stamps the poll.
            out=(F*16)()
            if lib.read_pose(buffer,now,out) and now>2_000_000:
                t=(now-1_100_000)/1_000_000;yaw=turn_rate*t
                ideal=(speed/turn_rate*math.sin(yaw),10,speed/turn_rate*(1-math.cos(yaw))) if turning else (speed*t,10,0)
                point=tuple(out[:3]);tangent=(math.cos(yaw),0,math.sin(yaw))
                errors.append(sum((point[i]-ideal[i])*tangent[i] for i in range(3)))
                if previous is not None:
                    steps.append(math.sqrt(sum((point[i]-previous[i])**2 for i in range(3)))*1_000_000/16667)
                previous=point
        return {'scenario':scenario,'timing':'sender' if timed else 'arrival',
                'speed_kmh':speed*3.6,'speed_std_m_s':statistics.pstdev(steps),
                'speed_min_m_s':min(steps),'speed_max_m_s':max(steps),
                'position_error_std_m':statistics.pstdev(errors),
                'max_position_error_m':max(abs(x) for x in errors),
                'hold_frames':sum(abs(x)<.001 for x in steps)}
    finally:lib.free_buffer(buffer)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path)
    args=parser.parse_args();SmoothingTests.setUpClass()
    modes=(False,True) if hasattr(SmoothingTests.lib,'push_timed') else (False,)
    report={'duration_seconds':20,'results':[simulate(timed,scenario) for scenario in ('jitter','batch','loss','turning-batch','turning-loss') for timed in modes]}
    content=json.dumps(report,indent=2)+'\n'
    if args.output:args.output.write_text(content)
    print(content)

if __name__=='__main__':main()
