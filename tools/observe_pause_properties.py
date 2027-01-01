#!/usr/bin/env python3
"""Read fixed native UI property descriptors; no UI values, calls or writes."""
import argparse
import hashlib
import os
from pathlib import Path
import stat
import struct

try:
    from . import capture_profile_code as code
except ImportError:
    import capture_profile_code as code

DESCRIPTORS = {
    'credits': (0xA9B8560, 0x39A3EB0, 0x39B0200, 0x6518720, 0xA9B8EF0),
    'user_profile': (0xA9B84E0, 0x39A4BC0, 0x39B0D30, 0x6CFA1F8, 0xA9B8EF0),
    'formatted_name': (0xAA851D0, 0x4306830, 0x4314520, 0x6E551B8, 0xAA89DB0),
    'xp': (0xA98FC40,0x385CEE0,0x3865090,0x64C7240,0xAA89DB0),
}
FIELDS = (0, 0x20, 0x28, 0x38, 0x48)
CONVERTERS={0x6D42E08:0x39BE060,0x6D42E10:0x2F95C60,0x6D42E18:0x4EB55C}
GARAGE_DESCRIPTORS = {
    'inworld_car_items': (0xAA5BF00,0x41C0B30,0,0x6E317C0,0xAA5C130),
    'is_buy_car_scene': (0xAB156C0,0x4DC2230,0,0x703F888,0xAB15720),
}
GARAGE_BASE_DESCRIPTORS = {
    'collection': (0xAB13800,0x4D6E250,0,0x65AC3E8,0xAB13A70),
    'groups': (0xAB13400,0x4D6EA00,0,0x651B420,0xAB13A70),
    'selected_item': (0xAB13980,0x4D70F20,0x4D96DB0,0x6C2AA28,0xAB13A70),
}
ALLOWED = {code.BASE + row[0] + field for row in DESCRIPTORS.values() for field in FIELDS} | {code.BASE+at for at in CONVERTERS}


def sample(read, *, descriptors=DESCRIPTORS, converters=CONVERTERS):
    """Only descriptor pointers are sampled. Returned data contains booleans."""
    allowed = {code.BASE+row[0]+field for row in descriptors.values() for field in FIELDS} | {code.BASE+at for at in converters}
    first = {a: struct.unpack('<Q', read(a, 8))[0] for a in sorted(allowed)}
    result = {}
    for name, (rva, getter, setter, label, owner) in descriptors.items():
        actual = [first[code.BASE+rva+field] for field in FIELDS]
        expected = [code.BASE+v if v else 0 for v in (0x63F8CF8, getter, setter, label, owner)]
        result[name] = dict(initialized=any(actual), matching=actual == expected)
    stable = all(struct.unpack('<Q', read(a, 8))[0] == v for a, v in first.items())
    converter_matching=all(first[code.BASE+at]==code.BASE+value for at,value in converters.items())
    return dict(kind='fixed-ui-property-metadata', read_only=True,
                state='unstable' if not stable else 'ready' if converter_matching and all(v['matching'] for v in result.values()) else 'unavailable',
                descriptors=result, bytes=2*len(allowed)*8,
                level_converter_matching=converter_matching if converters else None,
                ui_values_read=False, native_calls=False, game_changes=False)


def observe(pid, game, proc=Path('/proc'), *, plan='pause'):
    if plan not in ('pause','garage','garage-base'):
        raise code.CaptureError('unsupported UI descriptor plan')
    descriptors,converters = (DESCRIPTORS,CONVERTERS) if plan=='pause' else (GARAGE_DESCRIPTORS if plan=='garage' else GARAGE_BASE_DESCRIPTORS,{})
    allowed = {code.BASE+row[0]+field for row in descriptors.values() for field in FIELDS} | {code.BASE+at for at in converters}
    if type(pid) is not int or pid < 1:
        raise code.CaptureError('invalid process')
    process = proc/str(pid);game = Path(game)
    if not code.is_game(process):
        raise code.CaptureError('supported game unavailable')
    started = code.start_ticks(process)
    with game.open('rb') as stream:
        info = os.fstat(stream.fileno())
        if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= 1024**3:
            raise code.CaptureError('invalid supported executable')
        if hashlib.file_digest(stream, 'sha256').hexdigest() != code.BUILD:
            raise code.CaptureError('unsupported executable')
        disk = code.pe_identity(lambda at, size: os.pread(stream.fileno(), size, at))
    entries = code.mappings(process)
    code.mapped(entries, code.BASE, 64, info, process=process, game=game)
    if code.start_ticks(process) != started:
        raise code.CaptureError('process changed')
    fd = os.open(process/'mem', os.O_RDONLY)
    try:
        def validate():
            entries = code.mappings(process)
            code.mapped(entries, code.BASE, 64, info, process=process, game=game)
            loaded = code.pe_identity(lambda at, size: code.exact_read(fd, code.BASE+at, size))
            if loaded != disk:
                raise code.CaptureError('loaded executable identity changed')
            for rva, expected in code.ANCHORS:
                code.mapped_code_span(entries, code.BASE+rva, len(expected), info)
                if code.exact_read(fd, code.BASE+rva, len(expected)) != expected:
                    raise code.CaptureError('supported executable anchors differ')
            if code.start_ticks(process) != started:
                raise code.CaptureError('process changed')
        validate()
        def read(address, size):
            if address not in allowed or size != 8:
                raise code.CaptureError('UI metadata outside fixed plan')
            # This build's unpacked .data is anonymous. Permit only the fixed
            # descriptor fields after exact disk/header/code-anchor validation.
            region = [m for m in code.mappings(process) if m[0] <= address and address+size <= m[1]]
            if len(region) != 1 or region[0][2][:1] != b'r':
                raise code.CaptureError('UI metadata mapping unavailable')
            return code.exact_read(fd, address, size)
        result = sample(read,descriptors=descriptors,converters=converters)
        result['descriptor_plan']=plan
        validate()
        return result
    finally:
        os.close(fd)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', required=True, type=int)
    parser.add_argument('--game', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--plan',choices=('pause','garage','garage-base'),default='pause')
    args = parser.parse_args()
    try:
        result = observe(args.pid, args.game, plan=args.plan)
        code.write_report(args.output, result)
        print('UI descriptor check: '+result['state']+'; values/calls/writes=no')
    except (ValueError, OSError, struct.error):
        parser.exit(2, 'UI descriptor check refused; no calls or writes made.\n')


if __name__ == '__main__':
    main()
