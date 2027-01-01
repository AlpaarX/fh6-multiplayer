#!/usr/bin/env python3
"""Inspect AI population caps; explicitly probe zero caps with automatic restore.

Experimental diagnostic, not the server's disable-NPC backend. Uses the native
population service (type getter BFE9F0), not the separate density service. No
native calls, executable patches, archive edits, or vehicle pointer writes.
"""
import argparse
import datetime
import json
import os
from pathlib import Path
import signal
import struct
import time

from watch_spawn_loading import BASE, Reader, start_ticks
from probe_world import inventory, local_player, u32

ROOT = Path(__file__).resolve().parents[1]
FINGERPRINTS = {
    0xBFB014: bytes.fromhex('8b15baefc109'),
    0x2174F10: bytes.fromhex('488b8940010000488b0148ff6028'),
    0xBB42F0: bytes.fromhex('488b41408b4014c3'),
    0xBB42D0: bytes.fromhex('488b51404533c04c394158410f95c08b4218'),
}


def resolve(reader, validate_values=True):
    reader.validate()
    for rva, expected in FINGERPRINTS.items():
        if reader.read(BASE + rva, len(expected)) != expected:
            raise ValueError(f'population code fingerprint mismatch: {rva:x}')
    slots = reader.q(reader.q(reader.q(BASE + 0xA882A18) + 8) + 0xE8)
    slot = u32(reader, BASE + 0xA819FD4)
    if slot >= 1024:
        raise ValueError('population service slot out of bounds')
    owner = reader.q(slots + slot * 16)
    if reader.q(owner) != BASE + 0x6A5CD58:
        raise ValueError('population service type mismatch')
    festival, traffic = reader.q(owner + 0x120), reader.q(owner + 0x128)
    if reader.q(festival) != BASE + 0x6501C68 or reader.q(traffic) != BASE + 0x6DDF780:
        raise ValueError('population settings type mismatch')
    for offset, vtable, settings in ((0x138, 0x6501B58, festival), (0x140, 0x6501D60, traffic)):
        loader = reader.q(owner + offset)
        if reader.q(loader) != BASE + vtable or reader.q(loader + 0x40) != settings:
            raise ValueError('population loader/settings ownership mismatch')
    # Native BB6640 tick obtains these desired counts via virtual +40.
    # Festival BB42D0: override >= 0, otherwise max; traffic BB42F0: current max.
    fields = (festival + 0x14, festival + 0x18, traffic + 0x14)
    values = tuple(struct.unpack('<i', reader.read(at, 4))[0] for at in fields)
    if validate_values and not (0 <= values[0] <= 128 and -1 <= values[1] <= 128 and 0 <= values[2] <= 128):
        raise ValueError('population counts outside supported range')
    return owner, festival, traffic, fields, values


class Caps:
    """Capture once; restore every attempted write, including short writes."""
    def __init__(self, reader, write):
        self.reader, self.write = reader, write
        snapshot = resolve(reader)
        self.identity, self.original = snapshot[:4], snapshot[4]
        self.attempted = []

    def check(self, restoring=False):
        if resolve(self.reader, validate_values=not restoring)[:4] != self.identity:
            raise ValueError('population owner changed; refuse stale write')

    def disable(self):
        self.check()
        for at in self.identity[3]:
            self.attempted.append(at)
            if self.write(at, bytes(4)) != 4 or self.reader.read(at, 4) != bytes(4):
                raise RuntimeError('population cap write/readback failed')

    def restore(self):
        self.check(restoring=True)
        failures = []
        originals = dict(zip(self.identity[3], self.original))
        for at in reversed(self.attempted):
            data = struct.pack('<i', originals[at])
            try:
                if self.write(at, data) != 4 or self.reader.read(at, 4) != data:
                    failures.append(hex(at))
            except OSError:
                failures.append(hex(at))
        if failures:
            raise RuntimeError('population cap restore failed: ' + ', '.join(failures))
        self.attempted.clear()


def pool_counts(reader):
    owner = resolve(reader)[0]
    counts = {}
    for name, offset in (('festival', 0x138), ('traffic', 0x140)):
        controller = reader.q(reader.q(owner + offset) + 0x10)
        begin, end, capacity = struct.unpack('<QQQ', reader.read(controller + 0x20, 24))
        if not begin <= end <= capacity or end - begin > 4096 or (end - begin) % 8:
            raise ValueError('population controller pool bounds mismatch')
        counts[name] = (end - begin) // 8
    return counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', required=True, type=int)
    parser.add_argument('--zero-seconds', type=int, default=0)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.zero_seconds and not 1 <= args.zero_seconds <= 30:
        parser.error('zero-seconds must be 1..30')
    path = args.output or ROOT / 'recordings' / ('population-' + datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%d-%H%M%S-%f') + '.jsonl')
    reader = Reader(args.pid)
    writer = None
    caps = None
    try:
        identity = resolve(reader)
        local, speed = local_player(reader)
        paused = bool(reader.read(reader.q(reader.q(BASE + 0xA82A8C0) + 0x1D0) + 0x38, 1)[0])
        with path.open('x') as log:
            def emit(event, **data):
                row = {'event': event, 'time': time.monotonic(), **data}
                log.write(json.dumps(row) + '\n')
                log.flush()
                print(json.dumps({k: v for k, v in row.items() if k != 'vehicles'}), flush=True)

            emit('preflight', read_only=not args.zero_seconds, pid=args.pid, game_start=reader.start,
                 owner=hex(identity[0]), settings=[hex(x) for x in identity[1:3]],
                 caps=identity[4], pools=pool_counts(reader), paused=paused, local_speed_m_s=speed, **inventory(reader, local))
            if not args.zero_seconds:
                return
            if paused or speed >= .5:
                raise RuntimeError('park with the game unpaused before probing population caps')
            writer = os.open(f'/proc/{args.pid}/mem', os.O_RDWR)
            allowed = set(identity[3])

            def write(at, data):
                if at not in allowed or len(data) != 4 or start_ticks(args.pid) != reader.start:
                    raise ValueError('population write outside captured fields/process')
                return os.pwrite(writer, data, at)

            def stop(signum, frame):
                raise KeyboardInterrupt('stop requested; restoring population caps')

            signal.signal(signal.SIGTERM, stop)
            caps = Caps(reader, write)
            try:
                caps.disable()
                emit('caps_zero', seconds=args.zero_seconds, original=caps.original)
                deadline = time.monotonic() + args.zero_seconds
                while time.monotonic() < deadline:
                    caps.check()
                    if resolve(reader)[4] != (0, 0, 0):
                        raise RuntimeError('native population caps changed during probe')
                    car, speed = local_player(reader)
                    if car != local:
                        raise RuntimeError('local car changed during probe')
                    paused = bool(reader.read(reader.q(reader.q(BASE + 0xA82A8C0) + 0x1D0) + 0x38, 1)[0])
                    emit('sample_zero', caps=resolve(reader)[4], pools=pool_counts(reader), paused=paused, local_speed_m_s=speed, **inventory(reader, local))
                    time.sleep(1)
            finally:
                caps.restore()
                emit('caps_restored', verified=True, caps=resolve(reader)[4])
            for _ in range(5):
                emit('sample_restored', pools=pool_counts(reader), **inventory(reader, local))
                time.sleep(1)
            emit('complete', caps_restored=True, game_alive=Path(f'/proc/{args.pid}').exists())
    finally:
        if writer is not None:
            os.close(writer)
        os.close(reader.fd)


if __name__ == '__main__':
    main()
