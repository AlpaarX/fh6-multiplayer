#!/usr/bin/env python3
"""One-game/simulated-host skid integration. Requires explicit --execute.

No game input or forced process termination. A leave packet and the existing
cooperative test-stop event end the session; native ownership must drain first.
"""
import argparse
from dataclasses import replace
import hashlib
import json
import os
from pathlib import Path
import re
import socket
import struct
import subprocess
import time

import session_protocol as aux
from pose_protocol import Pose, encode
from pose_relay import Relay
from watch_spawn_loading import Reader, BASE
from watch_world_effects import inspect
from probe_world import local_player

ROOT=Path(__file__).resolve().parents[1]


def geometry(command,color):
    vectors=[struct.unpack_from('<3f',command,offset) for offset in (16,32,64,80,96)]
    _,material,layer,tilt=struct.unpack_from('<IIIf',command,48)
    return aux.SKID_GEOMETRY.pack(*(v for vector in vectors for v in vector),color,material,layer,tilt)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--execute',action='store_true')
    parser.add_argument('--pid',type=int,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--helper',type=Path,default=ROOT/'build/spawn_once.exe')
    args=parser.parse_args()
    if not args.execute:parser.error('explicit --execute is required for the native integration')
    # Refuse to overlap an existing native session, even if its launcher is gone.
    for proc in Path('/proc').iterdir():
        if not proc.name.isdigit():continue
        try:
            name=(proc/'comm').read_text().strip()
            arguments=(proc/'cmdline').read_bytes().split(b'\0')
        except OSError:continue
        owns_session=any(flag in arguments for flag in (b'--network',b'--module-network',b'--module-observe',b'--trainer',b'--module-copy-trial'))
        if owns_session or name in ('fh6-client.exe','spawn_once.exe') or name.startswith('skid-network-'):
            raise RuntimeError('disconnect the existing native session before this probe')
    args.output.mkdir(parents=True,exist_ok=False)
    reader=Reader(args.pid)
    try:
        reader.validate();_,_,manager=inspect(reader);car,speed=local_player(reader)
        control=reader.q(reader.q(BASE+0xa82a8c0)+0x1d0)
        if speed>=.5 or reader.read(control+0x38,1)[0]:raise RuntimeError('park and resume before the native test')
        physics=reader.q(car+0x7740);basis=struct.unpack('<12f',reader.read(physics-0x4f0,48))
        commands=(ROOT/'diagnostics/world-sync/skid-probe-commands.bin').read_bytes()
        if len(commands)!=1024:raise ValueError('prepared capture missing')
        color=0xff33aaee
        start=[geometry(commands[i*128:(i+1)*128],color) for i in range(4)]
        end=[geometry(commands[(i+4)*128:(i+5)*128],color) for i in range(4)]
        center=struct.unpack_from('<3f',commands,4*128+80)
        position=(center[0],center[1]+.5,center[2])
        local_model=struct.unpack('<I',reader.read(reader.q(car+0x2e0),4))[0]
        # The loaded local model is known to exist in this exact game build.
        # Arbitrary catalogue IDs can resolve to NUL_ placeholders.
        remote_model=local_model
        room=os.urandom(16);relay=Relay(room)
        server=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);server.bind(('127.0.0.1',0));server.setblocking(False)
        host=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);host.bind(('127.0.0.1',0));host.setblocking(False)
        endpoint=server.getsockname()
        blob=args.helper.read_bytes();digest=hashlib.sha256(blob).hexdigest()
        runtime=ROOT/'build/runs'/('skid-network-'+digest[:16]+'.exe');runtime.parent.mkdir(exist_ok=True)
        if runtime.exists():assert runtime.read_bytes()==blob
        else:runtime.write_bytes(blob)
        proton=Path.home()/'.local/share/Steam/steamapps/common/Proton - Experimental/proton'
        env={**os.environ,'STEAM_COMPAT_CLIENT_INSTALL_PATH':str(Path.home()/'.local/share/Steam'),
             'STEAM_COMPAT_DATA_PATH':str(Path.home()/'.local/share/Steam/steamapps/compatdata/3750441605'),
             'PROTON_USE_XALIA':'0','WINEDEBUG':'-all','FH6MP_ROOM':room.hex(),
             'FH6MP_RELAY_IP':endpoint[0],'FH6MP_RELAY_PORT':str(endpoint[1]),'FH6MP_PEER_ID':'2',
             'FH6MP_TEST_CYCLES':'1','FH6MP_CONTINUOUS_POSE':'1','FH6MP_IS_HOST':'0','FH6MP_NATIVE_AUDIO':'0',
             'FH6MP_TRAINER_DISABLE':'1'}
        log_path=args.output/'helper.log';log=log_path.open('w')
        process=subprocess.Popen([str(proton),'runinprefix',str(runtime),'--module-network'],env=env,stdout=log,stderr=subprocess.STDOUT)
        sequence=0;sent=0;left=False;ready_at=None;remote_car=remote_physics=0;stop_requested=False
        began=time.monotonic();next_pose=0;next_frame=0
        try:
            while process.poll() is None:
                now=time.monotonic();text=log_path.read_text(errors='replace')
                if not left and now>=next_pose:
                    sequence+=1
                    pose=Pose(peer=1,stream=100,sequence=sequence,car_id=remote_model,position=position,basis=basis,
                              sampled_us=int(now*1000000),engine_rpm=900.,engine_running=True)
                    host.sendto(encode(pose,room),endpoint);next_pose=now+.05
                for _ in range(128):
                    try:data,address=server.recvfrom(2048)
                    except BlockingIOError:break
                    for recipient,payload in relay.receive(data,address,now):server.sendto(payload,recipient)
                while True:
                    try:host.recvfrom(2048)
                    except BlockingIOError:break
                if ready_at is None:
                    match=re.search(r'SPAWN_STATUS state=4[^\n]*? car=(0x[0-9a-fA-F]+)',text)
                    if match:
                        ready_at=now;remote_car=int(match.group(1),16);remote_physics=reader.q(remote_car+0x7740)
                        print('SKID_NETWORK_PROXY_READY',flush=True)
                if ready_at is not None and not left and now>=next_frame and sent<8 and 2 in relay.peers:
                    recipient=relay.peers[2].pose.stream
                    payload=aux.SKID_HEADER.pack(recipient,int(now*1000000))
                    payload+=b''.join(struct.pack('<I',1|2|8)+end[i]+start[i] for i in range(4))
                    host.sendto(aux.encode(aux.Auxiliary(aux.SKID,1,100,5000+sent,payload),room),endpoint)
                    sent+=1;next_frame=now+.1
                if ready_at is not None and now-ready_at>=3 and not left:
                    sequence+=1;bye=replace(pose,sequence=sequence,kind=2)
                    host.sendto(encode(bye,room),endpoint);left=True
                    print(f'SKID_NETWORK_HOST_LEFT frames={sent}',flush=True)
                unavailable=ready_at is None and 'NETWORK_MODEL_UNAVAILABLE' in text
                if (now-began>90 or unavailable) and not stop_requested:
                    subprocess.run([str(proton),'runinprefix',str(runtime),'--stop-test'],env=env,check=False,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
                    stop_requested=True;left=True;print('SKID_NETWORK_COOPERATIVE_STOP_REQUESTED',flush=True)
                if not Path(f'/proc/{args.pid}').exists():raise RuntimeError('game exited during integration')
                time.sleep(.01)
        finally:
            if process.poll() is None:
                subprocess.run([str(proton),'runinprefix',str(runtime),'--stop-test'],env=env,check=False)
                print('SKID_NETWORK_WAITING_FOR_NATIVE_CLEANUP no_forced_termination=yes',flush=True)
                process.wait()
            log.close();server.close();host.close()
        reader.validate();_,_,current_manager=inspect(reader)
        registrations=struct.unpack('<84Q',reader.read(current_manager+8,42*16))
        text=log_path.read_text(errors='replace')
        match=re.search(r'NATIVE_SKID_CLEANUP submitted=(\d+) stopped=(\d+) error=(\d+) registration_released=yes',text)
        refused='SPAWN_REFUSED=another-spawn-helper-is-running' in text
        result={'helper_sha256':digest,'helper_exit':process.returncode,'frames_sent':sent,
                'status':'refused-existing-session' if refused else 'completed',
                'no_game_writes':refused,
                'remote_car':hex(remote_car),'remote_physics':hex(remote_physics),
                'registration_released':bool(remote_physics) and remote_physics not in registrations[::2],
                'native_submitted':int(match.group(1)) if match else 0,'native_stopped':int(match.group(2)) if match else 0,
                'native_error':int(match.group(3)) if match else None,'game_alive':True,
                'survived_60s':'survived_60s=yes' in text,'allocation_released':refused or 'allocation_released=yes' in text,
                'scope':'one real game with simulated host; not two-PC confirmation'}
        (args.output/'report.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result),flush=True)
        if not (process.returncode==0 and sent==8 and result['registration_released'] and result['native_submitted']>=32 and result['native_error']==0 and result['survived_60s'] and result['allocation_released']):
            raise RuntimeError('native skid network integration did not pass; inspect report and helper log')
    finally:os.close(reader.fd)


if __name__=='__main__':main()
