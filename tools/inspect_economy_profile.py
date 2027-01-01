#!/usr/bin/env python3
"""Read-only native profile field/type discovery; never records profile values.

No native calls, injection, suspension or game memory writes. This identifies
metadata only; a field's existence does not verify a setter or its lifecycle.
"""
import argparse
import json
from pathlib import Path
import struct
import time
from watch_spawn_loading import Reader, BASE


def members(reader, address):
    if reader.q(address) != BASE + 0x64a8cf0:
        raise ValueError('Unexpected profile map')
    head, count = struct.unpack('<QQ', reader.read(address + 8, 16))
    if not head or count > 8192 or reader.read(head + 25, 1) != b'\x01':
        raise ValueError('Invalid profile map bounds')
    pending, seen, result = [reader.q(head + 8)], set(), {}
    while pending:
        node = pending.pop()
        if node == head:
            continue
        if node in seen or len(seen) >= count:
            raise ValueError('Invalid profile map tree')
        seen.add(node)
        if reader.read(node + 25, 1) != b'\0' or reader.q(node + 0x70) != BASE + 0x6c96ca8:
            raise ValueError('Invalid profile map member')
        raw = reader.read(node + 36, 64)
        if b'\0' not in raw:
            raise ValueError('Unbounded profile key')
        name = raw.split(b'\0', 1)[0].decode('ascii')
        kind = struct.unpack('<I', reader.read(node + 0x80, 4))[0]
        result[name] = (kind, node + 0x70)
        pending.extend((reader.q(node), reader.q(node + 16)))
    if len(seen) != count:
        raise ValueError('Profile map changed while reading')
    return result


def inspect(reader, profile):
    if reader.q(profile) != BASE + 0x64a8d18 or reader.read(profile + 0x88, 1) != b'\x01':
        raise ValueError('Not a loaded native profile')
    root = members(reader, reader.q(profile + 0x58))
    kind, main = root.get('Main', (0, 0))
    if kind != 15:
        raise ValueError('Missing native Main map')
    fields = members(reader, reader.q(main + 8))
    if fields.get('Credits', (0, 0))[0] != 17:
        raise ValueError('Unsupported credit field identity')
    return {'root': [{'name': key, 'kind': value[0]} for key, value in sorted(root.items())],
            'Main': [{'name': key, 'kind': value[0]} for key, value in sorted(fields.items())]}


def discover(reader, seconds):
    needle = struct.pack('<Q', BASE + 0x64a8d18)
    deadline, matches = time.monotonic() + seconds, {}
    for line in Path(f'/proc/{reader.pid}/maps').read_text().splitlines():
        bounds, flags, *_ = line.split()
        begin, end = [int(value, 16) for value in bounds.split('-')]
        if not flags.startswith('rw') or flags[3] != 'p' or end - begin > 1024**3:
            continue
        for at in range(begin, end, 65536):
            if time.monotonic() >= deadline:
                raise ValueError('Profile search deadline reached; no changes made')
            try:
                data = reader.read(at, min(65536, end - at))
            except (OSError, ValueError):
                continue
            offset = data.find(needle)
            while offset >= 0:
                if offset % 8 == 0:
                    try:
                        matches[at + offset] = inspect(reader, at + offset)
                    except (OSError, ValueError, UnicodeError):
                        pass
                offset = data.find(needle, offset + 8)
    if len(matches) != 1:
        raise ValueError(f'Expected one loaded profile, found {len(matches)}; no changes made')
    return next(iter(matches.values()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int, required=True)
    parser.add_argument('--seconds', type=int, default=30)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if not 1 <= args.seconds <= 60:
        parser.error('Search must be bounded to 1..60 seconds')
    reader = Reader(args.pid)
    try:
        reader.validate()
        result = discover(reader, args.seconds)
        # Verify the process was not replaced during discovery.
        reader.validate()
        args.output.write_text(json.dumps({'read_only': True, 'fields': result}, indent=2) + '\n')
        print(f'Metadata only: {len(result["root"])} root fields, {len(result["Main"])} Main fields; {args.output}')
    finally:
        import os
        os.close(reader.fd)


if __name__ == '__main__':
    main()
