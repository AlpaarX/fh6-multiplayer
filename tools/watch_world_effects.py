#!/usr/bin/env python3
"""Observe smashable state transitions and skid counters; never write game memory.

The build-specific fields are investigation evidence, not a network object ABI.
Concurrent streaming can invalidate a sample; do not retain pointers for replay.
"""
import argparse
import json
import os
from pathlib import Path
import struct
import time

from watch_spawn_loading import BASE, Reader, start_ticks
from probe_world import local_player


def inspect(reader):
    pe = BASE + struct.unpack('<I', reader.read(BASE + 0x3c, 4))[0]
    if (reader.read(BASE, 2) != b'MZ' or reader.read(pe, 4) != b'PE\0\0'
            or struct.unpack('<I', reader.read(pe + 8, 4))[0] != 0x6aba8552
            or struct.unpack('<I', reader.read(pe + 0x50, 4))[0] != 0xb3c0000):
        raise ValueError('unsupported executable')
    simulation = reader.q(reader.q(reader.q(BASE + 0xa82a8c0) + 0x1d0) + 0x20)
    if reader.q(simulation) != BASE + 0x64b0cf0:
        raise ValueError('simulation identity changed')
    world = reader.q(simulation + 0x378)
    marks = reader.q(BASE + 0xa8ac050)
    if reader.q(world) != BASE + 0x64d4c28 or reader.q(marks) != BASE + 0x6b91b78:
        raise ValueError('world or skid manager identity changed')
    return simulation, world, marks


def objects(reader, world):
    maximum = struct.unpack('<i', reader.read(world + 0x9884, 4))[0]
    if not -1 <= maximum < 4096:
        raise ValueError('object slot bounds changed')
    if maximum == -1:
        return {}
    bits = reader.read(world + 0x93b0, ((maximum + 64) // 64) * 8)
    slots = reader.read(world + 0x390, (maximum + 1) * 8)
    result = {}
    for slot, (address,) in enumerate(struct.iter_unpack('<Q', slots)):
        if not bits[slot // 8] & (1 << (slot % 8)):
            continue
        try:
            data = reader.read(address, 0x1d0)
            if struct.unpack_from('<Q', data)[0] != BASE + 0x64d4b00:
                continue
            # Recheck the slot after reading: streaming can replace its owner.
            if reader.q(world + 0x390 + slot * 8) != address:
                continue
            result[(slot, address)] = data
        except (OSError, ValueError):
            continue
    if reader.read(world + 0x9884, 4) != struct.pack('<i', maximum):
        raise ValueError('object slots streamed during sample')
    return result


def describe(key, data):
    return {'slot': key[0], 'address': hex(key[1]),
            'type110': struct.unpack_from('<I', data, 0x110)[0],
            'state140': struct.unpack_from('<I', data, 0x140)[0],
            'related1c4': struct.unpack_from('<I', data, 0x1c4)[0],
            'position': struct.unpack_from('<3f', data, 0x90),
            'native_bytes': data.hex()}


def local_marks(reader, manager, physics):
    slots = reader.read(manager + 8, 42 * 16)
    found = [i for i, (owner, _) in enumerate(struct.iter_unpack('<QQ', slots))
             if owner == physics]
    if len(found) != 1:
        raise ValueError('local skid slot unavailable or ambiguous')
    slot = found[0]
    data = reader.read(manager + 0x2b0 + slot * 0x1e0, 4 * 0x50)
    if reader.q(manager + 8 + slot * 16) != physics:
        raise ValueError('local skid slot changed during sample')
    return slot, data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', required=True, type=int)
    parser.add_argument('--seconds', type=float, default=60)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--stop-file', type=Path,
                        help='finish cleanly when this new marker file appears')
    args = parser.parse_args()
    if not 0 < args.seconds <= 1800:
        parser.error('seconds must be greater than zero and at most 1800')
    if args.stop_file and args.stop_file.exists():
        parser.error('stop-file already exists; choose a new marker')
    reader = Reader(args.pid)
    try:
        identity = inspect(reader)
        car, _ = local_player(reader)
        physics = reader.q(car + 0x7740)
        mark_slot, mark_data = local_marks(reader, identity[2], physics)
        previous = objects(reader, identity[1])
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with args.output.open('x') as output:
            def emit(event, **values):
                output.write(json.dumps({'event': event, 'time': time.monotonic(), **values}) + '\n')
                output.flush()
            emit('baseline', pid=args.pid, start_ticks=reader.start, read_only=True,
                 managers=[hex(x) for x in identity],
                 local_car=hex(car), local_physics=hex(physics),
                 skid_slot=mark_slot, local_wheel_marks=mark_data.hex(),
                 objects=[describe(k, v) for k, v in previous.items()])
            print(f'READ_ONLY_CAPTURE_STARTED seconds={args.seconds:g} objects={len(previous)}', flush=True)
            deadline = time.monotonic() + args.seconds
            transitions = 0
            while time.monotonic() < deadline and not (args.stop_file and args.stop_file.exists()):
                if start_ticks(args.pid) != reader.start or inspect(reader) != identity:
                    raise ValueError('process or manager identity changed')
                try:
                    current = objects(reader, identity[1])
                except ValueError as error:
                    emit('sample_unavailable', reason=str(error))
                    time.sleep(.1)
                    continue
                for key, data in current.items():
                    old = previous.get(key)
                    if old is None:
                        emit('object_added', object=describe(key, data))
                    # A native pool can reuse the same slot AND address. A
                    # different shape/placement is a replacement, not damage.
                    replaced = old is not None and (old[0x38:0x40] != data[0x38:0x40]
                                                     or old[0x110:0x114] != data[0x110:0x114])
                    if replaced:
                        emit('object_replaced', before=describe(key, old), after=describe(key, data))
                    elif old is not None and old[0x140:0x144] != data[0x140:0x144]:
                        transitions += 1
                        emit('object_state', before=describe(key, old), after=describe(key, data))
                for key in previous.keys() - current.keys():
                    emit('object_removed', object=describe(key, previous[key]))
                counters = reader.read(identity[2] + 0x156500, 0xa0)
                if reader.q(car + 0x7740) != physics:
                    raise ValueError('local car physics changed; start a new capture')
                try:
                    slot, data = local_marks(reader, identity[2], physics)
                    if (slot, data) != (mark_slot, mark_data):
                        emit('local_skid_change', slot=slot, native_bytes=data.hex())
                        mark_slot, mark_data = slot, data
                except ValueError as error:
                    emit('sample_unavailable', reason=str(error))
                emit('sample', objects=len(current), added=len(current.keys()-previous.keys()),
                     removed=len(previous.keys()-current.keys()), skid_counters=counters.hex())
                previous = current
                time.sleep(.1)
            emit('complete', transitions=transitions, game_alive=Path(f'/proc/{args.pid}').exists())
            print(f'READ_ONLY_CAPTURE_COMPLETE transitions={transitions}', flush=True)
    finally:
        os.close(reader.fd)


if __name__ == '__main__':
    main()
