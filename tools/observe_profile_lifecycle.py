#!/usr/bin/env python3
"""Observe proven profile ownership/readiness metadata only; no native calls or writes."""
import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import struct
import sys
import time

if __package__:
    from . import capture_profile_code as code
else:
    import capture_profile_code as code

GLOBAL = code.BASE+0xA8109C8
MANAGER_VTABLE = code.BASE+0x64C4B08
PROFILE_VTABLE = code.BASE+0x64A8D18
FACADE_VTABLE = code.BASE+0x64C5320
GETTER = bytes.fromhex('488b0541cae009c3')
LOCATOR_CODE = ((0xA00640, bytes.fromhex('80797000488b01740448ff607048ff6078')),
                (0xA01470, bytes.fromhex('4883b98000000000750333c0c3488b4178488b08488b4110c3')),
                (0xA01FD0, bytes.fromhex('488b81800000004885c074154883f802720f488b4178488b08488b01488b4010c333c0c3')))
MAX_SAMPLES = 121
MAX_BYTES = 65536


class MetadataError(ValueError):
    pass


def pointer(value):
    return type(value) is int and 0x10000 <= value < 0x800000000000 and value % 8 == 0


def sample(read, aliases):
    """Fixed typed pointer chain. Never enters the profile map or economic values."""
    def q(address):
        return struct.unpack('<Q', read(address, 8))[0]
    def alias(kind, address):
        key = (kind, address)
        if key not in aliases:
            if len(aliases) >= MAX_SAMPLES*2:
                raise MetadataError('identity budget exceeded')
            aliases[key] = len(aliases)+1
        return aliases[key]
    root = q(GLOBAL)
    if not root:
        return dict(state='manager-unavailable', manager_present=False)
    if not pointer(root):
        raise MetadataError('manager root unavailable')
    root_type = q(root)
    signature = {(GLOBAL, 8): root, (root, 8): root_type}
    selection = {}
    if root_type == FACADE_VTABLE:
        def structural(address, size=8):
            value = q(address) if size == 8 else read(address, 1)[0]
            signature[address, size] = value
            return value
        mode = structural(root+0x70, 1)
        count = structural(root+0x80)
        if mode not in (0, 1) or not 0 <= count <= 16:
            raise MetadataError('facade selector outside proven bounds')
        # These are already-read structural selector fields, not profile values.
        selection = dict(facade_selector_mode=mode, facade_manager_count=count)
        sentinel = structural(root+0x78)
        if not pointer(sentinel) or sentinel == root:
            raise MetadataError('facade list sentinel unavailable')
        if count < (1 if mode else 2):
            for (address, size), value in signature.items():
                if (q(address) if size == 8 else read(address, 1)[0]) != value:
                    return dict(state='unstable')
            return dict(state='manager-unavailable', manager_present=False, **selection)
        first = structural(sentinel)
        if not pointer(first) or first in (root, sentinel):
            raise MetadataError('facade first node unavailable')
        selected = first
        if not mode:
            selected = structural(first)
            if not pointer(selected) or selected in (root, sentinel, first):
                raise MetadataError('facade second node unavailable')
        manager = structural(selected+0x10)
        if manager in (root, sentinel, first, selected):
            raise MetadataError('facade manager aliases structural nodes')
    elif root_type == MANAGER_VTABLE:
        manager = root
    else:
        raise MetadataError('manager root type does not match proven code')
    if not pointer(manager) or q(manager) != MANAGER_VTABLE:
        raise MetadataError('manager type does not match proven code')
    def stable():
        return all((q(address) if size == 8 else read(address, 1)[0]) == value
                   for (address, size), value in signature.items())
    profile = q(manager+0x178)
    if not profile:
        if not stable() or q(manager) != MANAGER_VTABLE or q(manager+0x178):
            return dict(state='unstable')
        return dict(state='profile-unavailable', manager_present=True, profile_present=False, **selection)
    if not pointer(profile) or q(profile) != PROFILE_VTABLE:
        raise MetadataError('profile type does not match proven code')
    ready = read(profile+0x88, 1)[0]
    if ready not in (0, 1):
        raise MetadataError('readiness outside proven states')
    map_pointer = q(profile+0x58)  # Presence only; never read the map or its fields.
    task = q(profile+0x450)
    if task and not pointer(task):
        raise MetadataError('pending-work pointer unavailable')
    completed = None
    if task:
        # Exact destructor relationship: load [profile+450], test byte [task+10].
        # Recheck ownership immediately before touching that one metadata byte.
        if (not stable() or q(manager) != MANAGER_VTABLE or q(manager+0x178) != profile or
                q(profile) != PROFILE_VTABLE or q(profile+0x450) != task):
            return dict(state='unstable')
        completed = bool(read(task+0x10, 1)[0])
    if (not stable() or q(manager) != MANAGER_VTABLE or
            q(manager+0x178) != profile or q(profile) != PROFILE_VTABLE or
            q(profile+0x450) != task or q(profile+0x58) != map_pointer or
            read(profile+0x88, 1)[0] != ready):
        return dict(state='unstable')
    return dict(state='observed', manager_present=True, profile_present=True,
                observed_owner_label=alias('profile', profile), ready=bool(ready),
                map_present=bool(map_pointer), pending_work_present=bool(task),
                observed_pending_label=alias('task', task) if task else None,
                completion_flag=completed, **selection)


def observe(pid, game, seconds, *, proc=Path('/proc')):
    if type(seconds) is not int or not 1 <= seconds <= 60:
        raise MetadataError('duration must be 1..60 seconds')
    process = proc/str(pid)
    started = code.start_ticks(process)
    identity = code.capture(pid, game, proc=proc, plan='profile_service_root')
    getter = next(v for v in identity['windows'] if v['name'] == 'manager_singleton_getter')
    if bytes.fromhex(getter['code_hex']) != GETTER:
        raise MetadataError('manager singleton getter differs')
    if code.start_ticks(process) != started:
        raise MetadataError('process changed before metadata observation')
    fd = os.open(process/'mem', os.O_RDONLY)
    rows, aliases = [], {}
    total = 0
    began = time.monotonic()
    try:
        while len(rows) < MAX_SAMPLES:
            if code.start_ticks(process) != started or not code.is_game(process):
                raise MetadataError('process changed during metadata observation')
            entries = code.mappings(process)
            def read(address, size):
                nonlocal total
                if size not in (1, 8) or total+size > MAX_BYTES:
                    raise MetadataError('metadata byte budget exceeded')
                if code.start_ticks(process) != started:
                    raise MetadataError('process changed during metadata observation')
                mapped = [m for m in entries if m[0] <= address and address+size <= m[1] and m[2][0:1] == b'r']
                if len(mapped) != 1:
                    raise MetadataError('metadata range unreadable')
                total += size
                return code.exact_read(fd, address, size)
            # Fixed code anchor is checked on this same read-only handle.
            for rva, expected in ((0xA03F80, GETTER), *LOCATOR_CODE, *code.ANCHORS):
                if code.exact_read(fd, code.BASE+rva, len(expected)) != expected:
                    raise MetadataError('runtime code changed during metadata observation')
            row = sample(read, aliases)
            row['elapsed_seconds'] = round(time.monotonic()-began, 3)
            rows.append(row)
            remaining = seconds-(time.monotonic()-began)
            if remaining <= 0:
                break
            time.sleep(min(.5, remaining))
        if code.start_ticks(process) != started:
            raise MetadataError('process changed after metadata observation')
        code.capture(pid, game, proc=proc, plan='profile_service_root')
        if code.start_ticks(process) != started:
            raise MetadataError('process changed after metadata observation')
    finally:
        os.close(fd)
    return dict(schema=1, kind='native-profile-metadata-observation', read_only=True,
                captured_at=datetime.now(timezone.utc).isoformat(), executable_sha256=code.BUILD,
                maximum_seconds=seconds, maximum_samples=MAX_SAMPLES,
                metadata_bytes=total, maximum_metadata_bytes=MAX_BYTES, samples=rows,
                identity_label_meaning='opaque-per-run-pointer-identities-may-ABA-reuse-not-native-generations',
                native_profile_switching='not-established')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int, required=True)
    parser.add_argument('--game', type=Path, required=True)
    parser.add_argument('--seconds', type=int, default=3)
    parser.add_argument('--output', type=Path, required=True, help='NEW private JSON report')
    args = parser.parse_args(argv)
    try:
        report = observe(args.pid, args.game, args.seconds)
        code.write_report(args.output, report)
    except (MetadataError, code.CaptureError, OSError, ValueError, struct.error) as error:
        print(json.dumps(dict(error='profile_metadata_refused',
                              reason=str(error) if isinstance(error, (MetadataError, code.CaptureError)) else 'permissions or output unavailable')),
              file=sys.stderr)
        return 2
    print(json.dumps(dict(event='profile_metadata_observed', samples=len(report['samples']),
                          metadata_bytes=report['metadata_bytes'], native_profile_switching='not-established')))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
