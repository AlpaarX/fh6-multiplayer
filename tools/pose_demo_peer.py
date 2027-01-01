"""Explicitly simulated second peer for the one-PC in-game integration test."""
import argparse
from dataclasses import replace
import math
import heapq
import secrets
import socket
import time
from pose_protocol import POSE, LEAVE, Pose, encode, decode
import session_protocol as auxiliary
from customization_peer import SpecTransfer
import car_spec
from pose_follow import FollowPlayer


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine-rpm-cycle",action="store_true",help="send engine states over UDP; never enables the native test sweep")
    parser.add_argument("--room", required=True)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=20067)
    parser.add_argument("--ready-log",help="start the follow trial clock after the native car reports ready")
    parser.add_argument("--follow-player",action="store_true",help="echo the actual local car twelve metres ahead and four metres right")
    parser.add_argument("--packet-jitter",action="store_true",help="deterministically delay and batch poses for local smoothing tests")
    parser.add_argument("--seconds", type=float, default=30)
    parser.add_argument("--switch-car-id", type=int)
    parser.add_argument("--switch-after", type=float, default=15)
    parser.add_argument("--spec-file", help="portable customization to send as the simulated peer")
    parser.add_argument("--chat", action="store_true", help="send a test greeting and acknowledge/echo local chat")
    parser.add_argument("--car-id", type=int, help="simulate a different remote car model")
    parser.add_argument("--anchor", required=True, help="Native client pose file: JSON position/basis/car_id")
    args = parser.parse_args()
    import json
    from pathlib import Path
    anchor = json.loads(Path(args.anchor).read_text())
    switched = False
    chat_sequence=0;chat_pending={};chat_seen=set();greeted=False
    room = bytes.fromhex(args.room); stream = secrets.randbits(64) or 1
    source_spec=None
    if args.spec_file:
        deadline=time.monotonic()+15
        while time.monotonic()<deadline:
            try:
                source_spec=Path(args.spec_file).read_bytes();car_spec.validate(source_spec);break
            except (OSError,ValueError):time.sleep(.05)
        if source_spec is None:raise RuntimeError('local customization export unavailable')
    transfer=SpecTransfer(2,stream,source_spec)
    position, basis = anchor["position"], anchor["basis"]
    follow=FollowPlayer(stream,anchor,args.car_id) if args.follow_player else None
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.connect((args.host, args.port)); sock.setblocking(False)
        start = time.monotonic(); sequence = 0; pose = None
        motion_start=None if follow and args.ready_log else start
        next_pose=start;next_aux=start;delayed=[];wire_sent=0;batch_due=None
        print("SIMULATED_PEER_START follow_player=yes ahead_metres=12 right_metres=4" if follow else "SIMULATED_PEER_START bounded_motion_metres=1.5 yaw_radians=0.18", flush=True)
        if args.packet_jitter:print("SIMULATED_NETWORK jitter_ms=1..27 batched_poses=3 source_timestamps=yes",flush=True)
        while True:
            if motion_start is not None and time.monotonic()-motion_start>=args.seconds:break
            if motion_start is None:
                if 'SPAWN_READY verified=yes' in Path(args.ready_log).read_text():
                    motion_start=time.monotonic();print('SIMULATED_DRIVING_TRIAL_READY seconds='+str(args.seconds),flush=True)
                elif time.monotonic()-start>120:
                    print('SIMULATED_FOLLOW_END reason=car-not-ready-within-120s',flush=True);break
            now=time.monotonic()
            elapsed = now-start; phase = elapsed*math.tau/8
            generated=now>=next_pose
            if generated:
                next_pose=next_pose+.05 if now-next_pose<.1 else now+.05
                if follow:
                    candidate=follow.next_pose(sequence+1,now)
                else:
                    offset, yaw = 1.5*math.sin(phase), .18*math.sin(phase)
                    target = tuple(position[i]+basis[8+i]*8+basis[i]*offset for i in range(3))
                    matrix = list(basis)
                    for row in range(3):
                        x, z = basis[row*4], basis[row*4+2]
                        matrix[row*4] = math.cos(yaw)*x+math.sin(yaw)*z
                        matrix[row*4+2] = -math.sin(yaw)*x+math.cos(yaw)*z
                        matrix[row*4+3] = 0.
                    sequence += 1
                    car_id = args.car_id if args.car_id is not None else anchor["car_id"]
                    if args.switch_car_id is not None and elapsed >= args.switch_after:
                        car_id = args.switch_car_id
                        if not switched:
                            print(f"SIMULATED_PEER_MODEL_SWITCH car_id={car_id}", flush=True)
                            switched = True
                    candidate = Pose(2, stream, sequence, car_id, target, tuple(matrix),sampled_us=time.monotonic_ns()//1000)
                if candidate is not None:
                    if args.engine_rpm_cycle:
                        stage=int(elapsed//6)%5
                        rpm=(1500.,4500.,0.,0.,2500.)[stage]
                        candidate=replace(candidate,engine_rpm=None if stage==3 else rpm,engine_running=stage not in (2,3))
                        if not hasattr(main,'engine_stage') or main.engine_stage!=stage:
                            main.engine_stage=stage
                            print(f'SIMULATED_ENGINE stage={stage} rpm={rpm} running={stage not in (2,3)} extension={stage!=3}',flush=True)
                    if args.engine_rpm_cycle and candidate.engine_rpm is not None:
                        angle=(elapsed*10+math.pi)%math.tau-math.pi
                        candidate=replace(candidate,wheel_phase=(angle,)*4,wheel_speed=(10.,)*4,steering=.25*math.sin(elapsed))
                    pose=candidate
                    if follow:sequence+=1
                    if args.packet_jitter:
                        index=sequence-1
                        delay=(.001,.019,.003,.027,.002,.011,.004,.023)[index%8]
                        if index%20==8:batch_due=now+.104
                        due=batch_due if index%20 in (8,9,10) and batch_due is not None else now+delay
                        heapq.heappush(delayed,(max(now,due),sequence,encode(pose,room)))
                    else:
                        sock.send(encode(pose, room));wire_sent+=1
            while delayed and delayed[0][0]<=now:
                sock.send(heapq.heappop(delayed)[2]);wire_sent+=1
            if args.chat and elapsed>2 and not greeted:
                chat_sequence+=1
                chat_pending[chat_sequence]=b'Local chat test ready. Press Y to type; Enter sends.'
                greeted=True
            try:
                while True:
                    raw=sock.recv(2048)
                    if not raw.startswith(auxiliary.MAGIC):
                        if follow:
                            try:follow.update(decode(raw,room),now)
                            except ValueError:pass
                        continue
                    try:message=auxiliary.decode(raw,room)
                    except ValueError:continue
                    if message.kind>=auxiliary.SPEC_BEGIN:
                        for response in transfer.receive(message):sock.send(auxiliary.encode(response,room))
                        continue
                    if not args.chat:continue
                    if message.kind==auxiliary.CHAT_ACK:
                        who,sender,seq=auxiliary.ACK.unpack(message.data)
                        if who==2 and sender==stream:chat_pending.pop(seq,None)
                    elif message.kind==auxiliary.CHAT:
                        chat_sequence+=1
                        ack=auxiliary.Auxiliary(auxiliary.CHAT_ACK,2,stream,chat_sequence,auxiliary.ACK.pack(message.peer,message.stream,message.sequence))
                        sock.send(auxiliary.encode(ack,room))
                        identity=(message.stream,message.sequence)
                        if identity not in chat_seen:
                            chat_seen.add(identity);chat_sequence+=1
                            chat_pending[chat_sequence]=(b'Echo: '+message.data)[:512].decode('utf-8',errors='ignore').encode()
                            print(f'SIMULATED_CHAT_RECEIVED bytes={len(message.data)}',flush=True)
            except (BlockingIOError, ConnectionRefusedError):
                pass
            if follow and (follow.left or follow.expired(now,start)):
                print("SIMULATED_FOLLOW_END reason=source-left-or-stale",flush=True);break
            if now>=next_aux:
                next_aux=now+.05
                for packet in transfer.tick():sock.send(auxiliary.encode(packet,room))
                if args.chat:
                    for seq,text in list(chat_pending.items())[:8]:
                        sock.send(auxiliary.encode(auxiliary.Auxiliary(auxiliary.CHAT,2,stream,seq,text),room))
            time.sleep(.005 if args.packet_jitter or follow else .05)
        if pose:
            sock.send(encode(replace(pose, kind=LEAVE, sequence=sequence+1), room))
        if follow:
            print(f"SIMULATED_DRIVE_RESULT max_speed_kmh={follow.max_speed_kmh:.3f} max_fast_seconds={follow.max_fast_seconds:.3f} source_poses={follow.source_poses}",flush=True)
        print(f"SIMULATED_SPEC_RESULT sent={transfer.committed} received={transfer.received is not None}",flush=True)
        print(f"SIMULATED_PEER_LEFT generated_poses={sequence} sent_poses={wire_sent}", flush=True)


if __name__ == "__main__":
    main()
