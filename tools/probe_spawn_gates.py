#!/usr/bin/env python3
"""Inspect native spawn gates, or explicitly run the isolated 30s blocker probe."""
import argparse
import datetime
import json
import math
import os
from pathlib import Path
import re
import struct
import subprocess
import time

from watch_spawn_loading import BASE, Reader, start_ticks
from probe_world import inventory, local_player
from probe_population import pool_counts

ROOT = Path(__file__).resolve().parents[1]


def hash_key(text):
    value = 0x811C9DC5
    for byte in text.encode('ascii'):
        value = ((value ^ byte) * 0x1000193) & 0xFFFFFFFF
    return value


def gates(reader):
    reader.validate()
    slots = reader.q(reader.q(reader.q(BASE + 0xA882A18) + 8) + 0xE8)
    owners, modules = [], []
    for index in range(1024):
        owner = reader.q(slots + index * 16)
        if not owner:
            continue
        try:
            vtable = reader.q(owner)
        except (OSError, ValueError):
            continue
        if vtable == BASE + 0x6A5D010:
            owners.append(owner)
        # The active probe temporarily changes this instance's vtable, so
        # capture it before launch and retain its identity for final audit.
        if vtable == BASE + 0x694EE88:
            modules.append(owner)
    if len(owners) != 1:
        raise ValueError('native spawning service missing or ambiguous')
    result = {'owner': hex(owners[0]), 'car_modules': [hex(x) for x in modules]}
    for index, name in enumerate(('TrafficSpawning', 'FestivalSpawning')):
        gate = reader.q(owners[0] + 0x1A0 + index * 8)
        if reader.q(gate) != BASE + 0x6DD7870:
            raise ValueError('native spawning gate type mismatch')
        length, capacity = struct.unpack('<QQ', reader.read(gate + 0x58, 16))
        text = gate + 0x48 if capacity <= 15 else reader.q(gate + 0x48)
        if length != len(name) or reader.read(text, length + 1) != name.encode() + b'\0':
            raise ValueError('native spawning gate name mismatch')
        head, count = struct.unpack('<QQ', reader.read(gate + 0x10, 16))
        if count > 128:
            raise ValueError('native spawning blocker count out of bounds')
        keys, node = [], reader.q(head)
        for _ in range(count):
            if node == head:
                raise ValueError('native blocker list shorter than count')
            keys.append(struct.unpack('<I', reader.read(node + 0x10, 4))[0])
            node = reader.q(node)
        if node != head:
            raise ValueError('native blocker list longer than count')
        result[name] = {'address': hex(gate), 'blockers': count, 'keys': keys}
    return result


def observe(reader, local):
    # NPC teardown can invalidate an unretained sample between two reads.
    # Retry sampling; never treat that as permission to terminate the helper.
    for attempt in range(3):
        try:
            current = gates(reader)
            vehicles = inventory(reader, local)
            for car in vehicles['vehicles']:
                car['generation'] = struct.unpack('<I', reader.read(reader.q(int(car['owner'], 16) + 0x2E0) + 0x308, 4))[0]
            return current, vehicles, pool_counts(reader)
        except (OSError, ValueError):
            if attempt == 2:
                raise
            time.sleep(.02)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int, required=True)
    parser.add_argument('--run-probe', action='store_true')
    args = parser.parse_args()
    reader = Reader(args.pid)
    initial = gates(reader)
    local, speed = local_player(reader)
    paused = bool(reader.read(reader.q(reader.q(BASE + 0xA82A8C0) + 0x1D0) + 0x38, 1)[0])
    if not args.run_probe:
        print(json.dumps({'read_only': True, 'pid': args.pid, 'paused': paused,
                          'local_speed_m_s': speed, 'gates': initial, 'pools': pool_counts(reader)}))
        os.close(reader.fd)
        return
    if paused or speed >= .5 or len(initial['car_modules']) != 1:
        raise RuntimeError('park unpaused with the original car-module route before running the probe')
    stage = Path((ROOT / 'diagnostics/world/spawn-gate-probe-build.txt').read_text().strip())
    binary = stage / 'build/spawn_once.exe'
    if not stage.name.startswith('fh6-spawn-gate-probe-') or not binary.is_file():
        raise ValueError('build the isolated native spawn-gate probe first')
    out = ROOT / 'recordings' / ('spawn-gates-' + datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%d-%H%M%S'))
    out.mkdir()
    (out / 'preflight.json').write_text(json.dumps({'pid': args.pid, 'start': reader.start,
        'gates': initial, 'binary': str(binary), 'local_speed_m_s': speed}, indent=2) + '\n')
    env = {**os.environ,
           'STEAM_COMPAT_DATA_PATH': str(Path.home() / '.local/share/Steam/steamapps/compatdata/3750441605'),
           'STEAM_COMPAT_CLIENT_INSTALL_PATH': str(Path.home() / '.local/share/Steam')}
    proton = Path.home() / '.local/share/Steam/steamapps/common/Proton - Experimental/proton'
    previous, samples, active_seen = {}, [], False
    key = None
    with (out / 'helper.log').open('w') as helper_log, (out / 'samples.jsonl').open('w') as log:
        helper = subprocess.Popen([str(proton), 'runinprefix', str(binary), '--module-observe'],
                                  env=env, stdout=helper_log, stderr=subprocess.STDOUT)
        print(json.dumps({'event': 'probe_started', 'evidence': str(out)}), flush=True)
        while True:
            if start_ticks(args.pid) != reader.start:
                raise RuntimeError('game process identity changed; helper retains its own cleanup responsibility')
            text = (out / 'helper.log').read_text()
            match = re.search(r'key=(FH6MP_[0-9a-fA-F]{8})', text)
            if match:
                key = hash_key(match.group(1))
            try:
                current, vehicles, pools = observe(reader, local)
            except (OSError, ValueError) as error:
                print(json.dumps({'event': 'sample_unavailable', 'reason': str(error)}), flush=True)
                if helper.poll() is not None:
                    break
                time.sleep(.5)
                continue
            current_cars = {(car['owner'], car['generation']): car for car in vehicles['vehicles']}
            activations, jumps = [], []
            for identity, car in current_cars.items():
                old = previous.get(identity)
                if old and car['active'] and not old['active']:
                    activations.append(car['owner'])
                if old and old['active'] and car['active'] and 'position' in old and 'position' in car:
                    distance = math.dist(old['position'], car['position'])
                    if distance > 100:
                        jumps.append({'owner': car['owner'], 'distance': distance})
            active = key is not None and all(key in current[name]['keys'] for name in ('TrafficSpawning', 'FestivalSpawning'))
            if active and not active_seen:
                print(json.dumps({'event': 'spawn_blockers_active', 'key_hash': key}), flush=True)
            if active_seen and not active:
                print(json.dumps({'event': 'spawn_blockers_removed'}), flush=True)
            active_seen = active
            row = {'time': time.monotonic(), 'blocked': active, 'gates': current,
                   'pools': pools, 'activations': activations, 'large_repositions': jumps,
                   'new_entities': [identity for identity in current_cars if previous and identity not in previous], **vehicles}
            samples.append(row)
            log.write(json.dumps(row) + '\n'); log.flush()
            print(json.dumps({k: v for k, v in row.items() if k not in ('vehicles', 'gates')}), flush=True)
            previous = current_cars
            if helper.poll() is not None:
                break
            time.sleep(.5)
    final = gates(reader)
    text = (out / 'helper.log').read_text()
    report = {'exit_code': helper.returncode, 'game_alive': True, 'key_hash': key,
              'blocker_samples': sum(row['blocked'] for row in samples),
              'blocker_removed': key is not None and all(key not in final[name]['keys'] for name in ('TrafficSpawning', 'FestivalSpawning')),
              'module_original': reader.q(int(initial['car_modules'][0], 16)) == BASE + 0x694EE88,
              'native_restoration_ack': 'WORLD_GATE_RESTORED owned=0' in text,
              'allocation_released': 'allocation_released=yes' in text,
              'survived_60s': 'survived_60s=yes' in text,
              'blocked_activations': sum(len(row['activations']) for row in samples if row['blocked']),
              'blocked_large_repositions': sum(len(row['large_repositions']) for row in samples if row['blocked']),
              'final_gates': final}
    (out / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({'event': 'complete', 'evidence': str(out), **report}), flush=True)
    os.close(reader.fd)


if __name__ == '__main__':
    main()
