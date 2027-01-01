#!/usr/bin/env python3
"""Supported-build native synth observations. Uses only the O_RDONLY Reader.

Offsets are established by captured 28f8d60, 28f98a0, 28fb6a0 and bank callbacks.
Objects are not retained; identity checks detect some, not all concurrent changes.
A loaded bank or nonempty parameter history is not proof of audible playback.
"""
import argparse
import json
import math
import os
import struct
import time
from watch_spawn_loading import BASE, Reader, start_ticks


def validate_synth_layout(reader):
    entries = {'0x28f8d60': '48895c241048896c241848894c240856', '0x28f98a0': '488bc448895010555356574154415541', '0x28fb6a0': '488bc4534881ec300100004889680848', '0x28ff420': '488bc448895818895010488948085556'}
    for rva, expected in entries.items():
        if reader.read(BASE+int(rva, 0), 16) != bytes.fromhex(expected):
            raise ValueError("unsupported native synth layout")


def sampler_snapshot(reader, address):
    # Native 2915750 constructs a 0x248-byte sampler; 2918070 writes RPM1f8.
    data = reader.read(address, 0x248)
    q = lambda off: struct.unpack_from('<Q', data, off)[0]
    rpm = struct.unpack_from('<f', data, 0x1f8)[0]
    if not math.isfinite(rpm):
        raise ValueError('non-finite sampler RPM')
    begin, end, capacity = q(0x70), q(0x78), q(0x80)
    if not begin <= end <= capacity or (end-begin)%16 or capacity-begin > 0x10000:
        raise ValueError('sampler output vector changed/invalid')
    buffers = []
    for entry in range(max(begin, end-4*16), end, 16):
        output = reader.q(entry)
        header = reader.read(output, 32)
        first, last, reserved, frame = struct.unpack('<QQQQ', header)
        if not first <= last <= reserved or (last-first)%4 or reserved-first > 0x10000:
            raise ValueError('sampler output buffer changed/invalid')
        count = min((last-first)//4, 256)
        values = struct.unpack('<'+'f'*count, reader.read(first, count*4)) if count else ()
        if not all(math.isfinite(value) for value in values):
            raise ValueError('non-finite sampler output')
        buffers.append({'frame': frame, 'samples': (last-first)//4,
                        'peak_first_256': max((abs(value) for value in values), default=0.0)})
    if reader.read(address+0x70, 24) != data[0x70:0x88]:
        raise ValueError('sampler output vector changed during sample')
    return {'address': hex(address), 'render_rpm_1f8': rpm, 'output_buffers': buffers}


def synth_snapshot(reader, owner, synth_override=0):
    if reader.q(owner) != BASE+0x64a3d38:
        raise ValueError('vehicle identity changed')
    owner_synth = reader.q(owner+0x8228)
    synth = synth_override or owner_synth
    if synth_override and owner_synth:
        raise ValueError("private synth unexpectedly also owned by car")
    if not synth:
        return {'present': False}
    # The native synth is a non-polymorphic 0x358-byte shared object, not a vtable.
    data = reader.read(synth, 0x358)
    q = lambda off: struct.unpack_from('<Q', data, off)[0]
    scalar = lambda off: struct.unpack_from('<f', data, off)[0]
    pending = struct.unpack_from('<I', data, 0x220)[0]
    history = q(0x208)
    newest = reader.q(history)  # insertion is immediately after the sentinel
    packet = None
    recent = []
    if q(0x210) and newest != history:
        raw = reader.read(newest, 0x60)
        packet = {'native_flag_10': raw[0x10], 'rpm': struct.unpack_from('<f', raw, 0x2c)[0],
                  'time': struct.unpack_from('<f', raw, 0x44)[0]}
        if not all(math.isfinite(packet[key]) for key in ('rpm', 'time')):
            raise ValueError('non-finite native synth parameters')
        node = newest
        seen = set()
        for _ in range(min(q(0x210), 8)):
            if node == history or node in seen:
                break
            seen.add(node)
            raw_node = reader.read(node, 0x60)
            value = struct.unpack_from('<f', raw_node, 0x2c)[0]
            if not math.isfinite(value):
                raise ValueError('non-finite history RPM')
            recent.append(value)
            node = struct.unpack_from('<Q', raw_node)[0]
        if reader.q(history) != newest:
            raise ValueError('synth parameter head changed during sample')
    banks = []
    for i in range(9):
        off = 0x228+i*32
        length, capacity = q(off+16), q(off+24)
        if length > capacity or length > 1024:
            raise ValueError('synth bank string invalid/changed')
        address = synth+off if capacity <= 15 else q(off)
        name = reader.read(address, length).decode('ascii', 'replace') if length else ''
        sampler = q(0x150+i*16)
        bank = {'name': name, 'reference_present': bool(sampler)}
        if sampler:
            bank['sampler'] = sampler_snapshot(reader, sampler)
        banks.append(bank)
    if reader.q(owner+0x8228) != owner_synth or reader.q(owner) != BASE+0x64a3d38:
        raise ValueError('synth identity changed during sample')
    scale = scalar(0x21c)
    if not math.isfinite(scale):
        raise ValueError('non-finite native synth RPM scale')
    return {'present': True, 'address': hex(synth), 'pending_bank_loads': pending,
            'parameter_history_entries': q(0x210), 'newest_parameters': packet,
            'recent_parameter_rpm': recent, 'rpm_scale': scale, 'banks': banks}


def backend_snapshot(reader, owner, instance_override=0):
    owner_instance = reader.q(owner+0x8238)
    instance = instance_override or owner_instance
    if not instance:
        return {'present': False}
    if instance_override and owner_instance:
        raise ValueError('private interface unexpectedly also owned by car')
    if reader.q(instance) != BASE+0x6b6abf0:
        raise ValueError('queued audio interface changed/type mismatch')
    backend = reader.q(instance+0x18)
    if reader.q(backend) != BASE+0x6b6aae0:
        raise ValueError('native audio backend changed/type mismatch')
    data = reader.read(backend, 0x1900)
    q = lambda off: struct.unpack_from('<Q', data, off)[0]
    position = struct.unpack_from('<3f', data, 0x18a0)
    if not all(math.isfinite(value) for value in position):
        raise ValueError('non-finite backend position')
    result = {'present': True, 'address': hex(backend),
              'flags_10c': struct.unpack_from('<I', data, 0x10c)[0],
              'engine_event_state_108': struct.unpack_from('<I', data, 0x108)[0],
              'native_gain_18e8': struct.unpack_from('<f', data, 0x18e8)[0],
              'engine_parameter_cache': [
                  {'index': i, 'id': hex(q(0x128+i*16)),
                   'value': struct.unpack_from('<f', data, 0x130+i*16)[0]}
                  for i in range(42)],
              'engine_callback_closure_3c8': hex(q(0x3c8)),
              'native_flags_18f8_18fc': list(data[0x18f8:0x18fd]),
              'event_50': hex(q(0x50)), 'native_object_1510': hex(q(0x1510)),
              'synth_1840': hex(q(0x1840)), 'position_18a0': position}
    if reader.q(owner+0x8238) != owner_instance or reader.q(instance+0x18) != backend:
        raise ValueError('audio backend identity changed during sample')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int, required=True)
    parser.add_argument('--owner', type=lambda value: int(value, 0), required=True)
    parser.add_argument('--seconds', type=int, default=2, choices=range(1, 31))
    args = parser.parse_args()
    reader = Reader(args.pid)
    try:
        reader.validate()
        validate_synth_layout(reader)
        print(json.dumps({'read_only': True, 'pid': args.pid, 'start_ticks': reader.start}))
        start = time.monotonic()
        while time.monotonic()-start < args.seconds:
            if start_ticks(args.pid) != reader.start:
                raise ValueError('process identity changed')
            try:
                result = synth_snapshot(reader, args.owner)
            except (OSError, ValueError) as error:
                result = {'unavailable': str(error)}
            print(json.dumps({'elapsed': time.monotonic()-start, 'synth': result}), flush=True)
            time.sleep(.05)
    finally:
        os.close(reader.fd)


if __name__ == '__main__':
    main()
