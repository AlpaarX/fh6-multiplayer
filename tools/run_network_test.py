#!/usr/bin/env python3
"""Bounded one-PC test: real game client + UDP relay + simulated second peer."""
import argparse
import datetime
import os
import json
import re
from pathlib import Path
import secrets
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--background', action='store_true')
    route=parser.add_mutually_exclusive_group()
    route.add_argument('--module-route', action='store_true', help='engine-owned callback (default)')
    route.add_argument('--application-route', action='store_true', help='legacy application hook comparison')
    parser.add_argument('--switch-car-id', type=int)
    parser.add_argument('--switch-after', type=float, default=15)
    parser.add_argument('--customization',action='store_true')
    parser.add_argument('--peer-audio',action='store_true',help='test UDP engine RPM, engine-off, missing extension and recovery without native sweep')
    parser.add_argument('--native-audio',action='store_true',help='independent native audio request/RPM diagnostic; requires a different --car-id')
    parser.add_argument('--local-reference',action='store_true',help='diagnostic direct game-thread source copy without network sampling')
    parser.add_argument('--presentation-reference',action='store_true',help='diagnostic native wheel/steering/RPM mirror; requires --follow-player')
    parser.add_argument('--presentation-sweep',action='store_true',help='isolated proxy-only wheel/steering/RPM cycle while your own car idles')
    parser.add_argument('--presentation-engine-on',action='store_true',help='DISABLED after the 2026-11-02 native trial crash')
    parser.add_argument('--continuous-pose',action='store_true',help='diagnostic native setters without the placement reset wrapper')
    parser.add_argument('--follow-player',action='store_true')
    parser.add_argument('--packet-jitter',action='store_true')
    parser.add_argument('--chat',action='store_true')
    parser.add_argument('--rejoin',action='store_true',help='disconnect and reconnect a new simulated peer stream')
    parser.add_argument('--car-id', type=int, help='simulated remote model ID')
    parser.add_argument('--seconds', type=int, default=30)
    parser.add_argument('--coast-windows', action='store_true', help='bounded experimental physics coasting during maintenance')
    args = parser.parse_args()
    if args.peer_audio and (args.native_audio or args.application_route or args.car_id is None):
        parser.error('--peer-audio requires --car-id and module route; omit --native-audio')
    if args.native_audio and (args.application_route or args.car_id is None or args.customization or args.rejoin or
                             args.switch_car_id is not None or args.follow_player or args.local_reference or
                             args.continuous_pose or args.coast_windows):
        parser.error('--native-audio requires a dedicated module-route test with --car-id')
    if args.presentation_engine_on:
        parser.error('--presentation-engine-on is disabled after a game crash; candidate preserved under diagnostics/presentation/engine-on-crash-20261102')
    if args.presentation_reference or args.presentation_sweep:
        parser.error('presentation trials are paused after a game crash; finish read-only crash analysis before resuming native tests')
    if args.presentation_sweep:args.presentation_reference=True
    if args.presentation_reference:args.local_reference=True
    if args.local_reference:
        args.continuous_pose=True
        if not args.follow_player:parser.error('--local-reference requires --follow-player')
    if args.continuous_pose and args.application_route:
        parser.error('--continuous-pose requires the module route')
    if args.follow_player and (args.customization or args.rejoin or args.switch_car_id is not None):
        parser.error('--follow-player is a dedicated driving test; omit customization/rejoin/model switching')
    if args.coast_windows and not args.application_route:
        parser.error('--coast-windows requires --application-route')
    if not 10 <= args.seconds <= 300:
        parser.error('--seconds must be 10..300')
    if args.switch_car_id is not None and not 5 <= args.switch_after <= args.seconds-5:
        parser.error('model switch must leave at least five seconds on each side')
    demo_options = (['--car-id',str(args.car_id)] if args.car_id is not None else [])
    if args.peer_audio:demo_options+=['--engine-rpm-cycle']
    if args.chat:demo_options+=['--chat']
    if args.packet_jitter:demo_options+=['--packet-jitter']
    if args.follow_player:demo_options+=['--follow-player']
    if args.customization:demo_options+=['--customization']
    if args.switch_car_id is not None:
        demo_options += ['--switch-car-id',str(args.switch_car_id),'--switch-after',str(args.switch_after)]
    if args.background:
        unit = 'fh6-network-test'
        if subprocess.run(['systemctl', '--user', 'is-active', '--quiet', unit]).returncode == 0:
            print('Network test already running. F7 in game requests cleanup.')
            return 0
        if '--engine-rpm-cycle' in demo_options:demo_options.remove('--engine-rpm-cycle')
        command = ['systemd-run', '--user', f'--unit={unit}', '--collect', f'--working-directory={ROOT.parent}/Forza Horizon 6']
        for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'XDG_RUNTIME_DIR', 'DBUS_SESSION_BUS_ADDRESS'):
            if name in os.environ:
                command.append(f'--setenv={name}={os.environ[name]}')
        subprocess.run([*command, sys.executable, str(Path(__file__).resolve()), *(['--peer-audio'] if args.peer_audio else []), *(['--native-audio'] if args.native_audio else []), *(['--rejoin'] if args.rejoin else []), *(['--continuous-pose'] if args.continuous_pose else []), *(['--local-reference'] if args.local_reference else []), *(['--presentation-reference'] if args.presentation_reference else []), *(['--presentation-sweep'] if args.presentation_sweep else []), *(['--presentation-engine-on'] if args.presentation_engine_on else []), *(['--coast-windows'] if args.coast_windows else []), *(['--application-route'] if args.application_route else ['--module-route']), '--seconds', str(args.seconds), *demo_options], check=True)
        return 0
    subprocess.run(['make', '-C', str(ROOT), 'spawn'], check=True)
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%d-%H%M%S-%f')
    room = secrets.token_hex(16)
    anchor = ROOT/'recordings'/f'network-anchor-{stamp}.json'
    log = ROOT/'recordings'/f'network-test-{stamp}.log'
    env = {**os.environ, 'FH6MP_ROOM': room, 'FH6MP_RELAY_IP': '127.0.0.1',
           'FH6MP_RELAY_PORT': '20067', 'FH6MP_PEER_ID': '1', 'FH6MP_TEST_CYCLES':'2' if args.rejoin else '1',
           'FH6MP_ANCHOR': 'Z:' + str(anchor).replace('/', '\\')}
    if args.continuous_pose:env['FH6MP_CONTINUOUS_POSE']='1'
    if args.peer_audio:env.pop('FH6MP_NATIVE_AUDIO',None)
    if args.native_audio:env['FH6MP_NATIVE_AUDIO']='1'
    if args.local_reference:env['FH6MP_LOCAL_REFERENCE']='1'
    if args.presentation_reference:env['FH6MP_PRESENTATION_REFERENCE']='1'
    if args.presentation_sweep:env['FH6MP_PRESENTATION_SWEEP']='1'
    if args.presentation_engine_on:env['FH6MP_PRESENTATION_ENGINE_ON']='1'
    if args.coast_windows:
        env['FH6MP_COAST_WINDOWS']='1'
    if args.customization:
        env['FH6MP_CUSTOMIZATION']='1'
        demo_options.remove('--customization')
        spec_file=anchor.with_suffix('.spec')
        env['FH6MP_SPEC_EXPORT']='Z:'+str(spec_file).replace('/','\\')
        demo_options+=['--spec-file',str(spec_file)]
    print(f'NETWORK_TEST_LOG={log}', flush=True)
    with log.open('x') as out:
        relay = subprocess.Popen([sys.executable, '-u', str(ROOT/'tools/pose_relay.py'), '--room', room], stdout=out, stderr=subprocess.STDOUT)
        native = demo = None
        try:
            time.sleep(.3)
            if relay.poll() is not None:
                raise RuntimeError('Relay failed to bind; inspect log')
            native = subprocess.Popen([sys.executable, '-u', str(ROOT/'tools/run_spawn.py'), '--application-network' if args.application_route else '--network'], env=env, stdout=out, stderr=subprocess.STDOUT)
            deadline = time.monotonic()+30
            while not anchor.exists():
                if native.poll() is not None or time.monotonic()>deadline:
                    raise RuntimeError('Native client did not produce local pose; inspect log')
                time.sleep(.1)
            demo_command=[sys.executable, '-u', str(ROOT/'tools/pose_demo_peer.py'), '--room', room,
                          '--anchor', str(anchor), '--seconds', str(args.seconds), *demo_options]
            if args.follow_player:demo_command+=['--ready-log',str(log)]
            demo = subprocess.Popen(demo_command, stdout=out, stderr=subprocess.STDOUT)
            rejoined=False;rejoin_deadline=None
            # A live native owner must finish its own cleanup; never terminate it.
            while native.poll() is None:
                if demo.poll() is not None and demo.returncode:
                    subprocess.run([sys.executable,str(ROOT/'tools/run_spawn.py'),'--stop-test'],env=env,stdout=out,stderr=subprocess.STDOUT)
                    break
                if args.rejoin and not rejoined and demo.poll()==0:
                    if rejoin_deadline is None:rejoin_deadline=time.monotonic()+30
                    if 'survived_1s=yes' in log.read_text():
                        out.write('SIMULATED_PEER_REJOIN new_stream=yes\n');out.flush()
                        demo=subprocess.Popen(demo_command,stdout=out,stderr=subprocess.STDOUT)
                        rejoined=True
                    elif time.monotonic()>rejoin_deadline:
                        subprocess.run([sys.executable,str(ROOT/'tools/run_spawn.py'),'--stop-test'],env=env,stdout=out,stderr=subprocess.STDOUT)
                        break
                time.sleep(.1)
            result = native.wait()
            demo.wait()
            out.flush()
            transcript = log.read_text()
            match = re.search(r'NETWORK_MOTION_RESULT applied=(\d+) last_sequence=(\d+) observed_span=\(([^)]+)\) observed_yaw_span=([\d.]+)', transcript)
            spans = [float(x) for x in match[3].split(',')] if match else [0., 0., 0.]
            cadence = re.search(r'NETWORK_UPDATE_CADENCE route=(\w+) max_observed_gap_ms=(\d+) samples=(\d+) maintenance_windows=(\w+)', transcript)
            model = re.search(r'NETWORK_MODEL_RESULT requested_id=(\d+) created_id=(\d+) asset=(\S+) verified=(\w+)', transcript)
            proof = {'requested_car_id':args.car_id, 'model_verified':bool(model and model[4]=='yes'),
                     'created_car_id':int(model[2]) if model else None, 'model_asset':model[3] if model else None,
                     'module_route': not args.application_route, 'duration_seconds': args.seconds,
                     'max_observed_update_gap_ms': int(cadence[2]) if cadence else None,
                     'simulated_peer': True, 'two_pc_test': False, 'user_visual_confirmation': 'record separately',
                     'native_exit': result, 'applied': int(match[1]) if match else 0,
                     'observed_span_metres': spans, 'observed_yaw_span_radians': float(match[4]) if match else 0.,
                     'native_lifecycle_passed': 'mode=6 ready=yes removed=yes original_code=yes callback_original=yes allocation_released=yes survived_60s=yes' in transcript,
                     'peer_left': 'NETWORK_PEER_LEFT' in transcript,
                     'customization_payload_verified': 'NETWORK_CUSTOMIZATION_PAYLOAD verified=yes' in transcript,
                     'customization_visual_verified': None,
                     'chat_received': 'CHAT_RECEIVED' in transcript, 'chat_delivered':'CHAT_DELIVERED' in transcript}
            all_models = re.findall(r'NETWORK_MODEL_RESULT requested_id=(\d+) created_id=(\d+) asset=(\S+) verified=(\w+)', transcript)
            proof['models'] = [{'requested_id':int(m[0]),'created_id':int(m[1]),'asset':m[2],'verified':m[3]=='yes'} for m in all_models]
            proof['model_switch_passed'] = args.switch_car_id is None or (len(all_models)==2 and int(all_models[-1][1])==args.switch_car_id and 'NETWORK_MODEL_CHANGED' in transcript)
            proof['model_verified'] = bool(all_models) and all(m[3]=='yes' and not m[2].startswith('NUL_') for m in all_models) and proof['model_switch_passed']
            cadences = re.findall(r'NETWORK_UPDATE_CADENCE route=(\w+) max_observed_gap_ms=(\d+) samples=(\d+) maintenance_windows=(\w+)', transcript)
            proof['max_observed_update_gap_ms'] = max((int(c[1]) for c in cadences), default=None)
            proof['continuous_updates_passed'] = bool(cadences) and all(int(c[2])>20 and int(c[1])<500 and c[3]=='none' for c in cadences)
            updates = re.findall(r'NETWORK_MOTION_RESULT applied=(\d+)', transcript)
            proof['applied'] = sum(int(n) for n in updates)
            proof['rejoin_passed'] = not args.rejoin or (rejoined and len(all_models)>=2 and transcript.count('NETWORK_PEER_LEFT')>=2 and 'survived_1s=yes' in transcript)
            timed=re.findall(r'NETWORK_SMOOTHING[^\n]* timed=(\d+)',transcript)
            proof['sender_timed_received']=max((int(n) for n in timed),default=0)
            proof['packet_jitter_requested']=args.packet_jitter
            drive=re.search(r'SIMULATED_DRIVE_RESULT max_speed_kmh=([\d.]+) max_fast_seconds=([\d.]+) source_poses=(\d+)',transcript)
            proof['local_reference_control']=args.local_reference
            proof['presentation_reference_control']=args.presentation_reference
            proof['presentation_sweep_control']=args.presentation_sweep
            proof['presentation_engine_on_control']=args.presentation_engine_on
            proof['continuous_pose_diagnostic']=args.continuous_pose
            proof['follow_player']=args.follow_player
            proof['max_driving_speed_kmh']=float(drive[1]) if drive else None
            proof['max_seconds_above_100_kmh']=float(drive[2]) if drive else None
            proof['road_speed_test_qualified']=bool(drive and float(drive[2])>=5)
            proof['passed'] = ((args.application_route or (proof['continuous_updates_passed'] and proof['model_verified'])) and result == 0 and proof['native_lifecycle_passed'] and proof['peer_left'] and
                               proof['rejoin_passed'] and (not args.packet_jitter or proof['sender_timed_received']>20) and (not args.customization or proof['customization_payload_verified']) and
                               proof['applied'] > 20 and (args.presentation_sweep or max(spans[0], spans[2]) > .5) and
                               (True if args.presentation_reference else proof['road_speed_test_qualified'] if args.follow_player else proof['observed_yaw_span_radians'] > .05))
            if args.native_audio or args.peer_audio:
                audio=re.search(r'NATIVE_AUDIO_RESULT attached=(\w+) updates=(\d+) error=(\d+) callbacks=(\d+) active=(\d+) quiescent=(\w+)',transcript)
                proof['native_audio_requested']=True
                proof['native_audio_attached']=bool(audio and audio[1]=='yes' and int(audio[2])>20 and audio[3]=='0' and audio[4]=='0' and audio[5]=='0' and audio[6]=='yes')
                proof['passed']=proof['passed'] and proof['native_audio_attached']
            automated=proof['passed']
            if args.native_audio or args.peer_audio:
                proof.update(automated_checks_passed=automated,engine_audio_verified=None,passed=False,peer_audio_requested=args.peer_audio,native_sweep=not args.peer_audio)
            if args.presentation_reference:
                proof.update(automated_checks_passed=automated,wheel_animation_verified=None,
                             steering_animation_verified=None,engine_audio_verified=None,
                             presentation_goal_passed=None,passed=False)
            log.with_suffix('.json').write_text(json.dumps(proof, indent=2)+'\n')
            out.write(f'NETWORK_TEST_EXIT={result} verified_motion={proof["passed"]}\n');out.flush()
            return 0 if automated else 1
        finally:
            if native is not None and native.poll() is None:
                if demo is not None and demo.poll() is None:
                    demo.terminate();demo.wait()  # timeout triggers native cleanup
                native.wait()
            relay.terminate();relay.wait()


if __name__ == '__main__':
    raise SystemExit(main())
