#!/usr/bin/env python3
"""Extract observed fracture ancestry from a read-only world-effects capture.

Native placement references identify ancestry within this capture. They have
NOT been established as identifiers shared by two PCs; never replay them as
native addresses, slot numbers, or handles from another process.
"""
import argparse
import json
import math
import os
from pathlib import Path
import struct


def fractures(rows, *, statistics=None):
    """Resolve only unique, currently observed local ancestry generations.

    Removal is not a new observation of an intact parent. Native placement bytes
    can be reused, so neither their cache nor deduplication may outlive an owner.
    This deliberately refuses gaps/ambiguity rather than creating a replay ID.
    """
    active, placements, result = {}, {}, []
    generation = 0
    counters = dict(unmatched_children=0, ambiguous_children=0, retired_parents=0)

    def decode(obj):
        if type(obj) is not dict or type(obj.get('slot')) is not int or not 0 <= obj['slot'] < 4096:
            raise ValueError('invalid local object slot')
        address, encoded = obj.get('address'), obj.get('native_bytes')
        if (type(address) is not str or not address.startswith('0x') or len(address) > 18 or
                type(encoded) is not str or not 0x1c8*2 <= len(encoded) <= 0x1d0*2):
            raise ValueError('invalid native object record')
        pointer = int(address, 16)
        raw = bytes.fromhex(encoded)
        if not pointer or len(raw) < 0x1c8:
            raise ValueError('incomplete native object record')
        pose = struct.unpack_from('<12f', raw, 0x60)+struct.unpack_from('<3f', raw, 0x90)
        if not all(math.isfinite(value) for value in pose):
            raise ValueError('invalid recorded transform')
        return (obj['slot'], pointer), raw, struct.unpack_from('<I', raw, 0x140)[0]

    def retire(owner):
        previous = active.pop(owner, None)
        if previous is not None:
            owners = placements[previous['key']]
            owners.remove(owner)
            if not owners:
                del placements[previous['key']]
            counters['retired_parents'] += 1

    def activate(record, stamp):
        nonlocal generation
        owner, raw, state = record
        if state not in (0, 4):
            return
        key = raw[0x30:0x40]
        fingerprint = key+raw[0x110:0x114]
        previous = active.get(owner)
        if previous is not None and previous['fingerprint'] == fingerprint:
            return  # Keep the original intact pose, not a later moved body.
        retire(owner)
        generation += 1
        active[owner] = dict(key=key, fingerprint=fingerprint, raw=raw,
                             seen=stamp, generation=generation, emitted=False)
        placements.setdefault(key, set()).add(owner)

    def observe(record, stamp):
        owner, raw, state = record
        if state != 5:
            activate(record, stamp)
            return
        # Native a99460 copies the source placement into child+a8/b0. Those
        # bytes prove ancestry only while a single local parent generation lives.
        key = raw[0xa8:0xb8]
        matches = placements.get(key, set())
        if len(matches) != 1:
            counters['ambiguous_children' if matches else 'unmatched_children'] += 1
            return
        source = next(iter(matches))
        parent = active[source]
        if parent['emitted']:
            return
        parent['emitted'] = True
        original = parent['raw']
        result.append(dict(event='observed_fracture', time=stamp,
                           parent_seen_at=parent['seen'], identity_scope='local_capture',
                           source_generation=parent['generation'], native_placement=key.hex(),
                           position=struct.unpack_from('<3f', original, 0x90),
                           basis=struct.unpack_from('<12f', original, 0x60),
                           local_resource=struct.unpack_from('<I', original, 0x110)[0],
                           source_slot=source[0], first_debris_slot=owner[0]))

    for row in rows:
        event = row['event']
        if event in ('sample_unavailable', 'complete'):
            active.clear(); placements.clear()
            continue
        if event not in ('baseline', 'object_added', 'object_removed', 'object_replaced', 'object_state'):
            continue
        stamp = row['time']
        if type(stamp) not in (int, float) or not math.isfinite(stamp):
            raise ValueError('invalid observation time')
        if event == 'baseline':
            active.clear(); placements.clear()
            # Existing debris at baseline does not establish a new fracture.
            for obj in row['objects']:
                activate(decode(obj), stamp)
        elif event == 'object_removed':
            retire(decode(row['object'])[0])
        elif event == 'object_added':
            record = decode(row['object'])
            retire(record[0])  # A new object cannot inherit a stale pool owner.
            observe(record, stamp)
        else:
            before, after = decode(row['before']), decode(row['after'])
            # "before" is an older sample, not a fresh parent observation.
            # It must never revive an owner retired by streaming or a gap.
            known = active.get(before[0])
            fingerprint = before[1][0x30:0x40]+before[1][0x110:0x114]
            if known is not None and known['fingerprint'] != fingerprint:
                retire(before[0])
            if event == 'object_replaced' or before[2] != 5:
                observe(after, stamp)
            if event == 'object_replaced' or after[2] not in (0, 4):
                retire(before[0])
            if after[2] in (0, 4):
                activate(after, stamp)
    if statistics is not None:
        statistics.update(counters, observed_fractures=len(result))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    statistics = {}
    with args.capture.open() as source:
        events = fractures((json.loads(line) for line in source), statistics=statistics)
    fd = os.open(args.output, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, 'w') as output:
        for event in events:
            output.write(json.dumps(event) + '\n')
    print(f'OBSERVED_FRACTURES unique={len(events)} identity_scope=local_capture '
          f'unmatched={statistics["unmatched_children"]} ambiguous={statistics["ambiguous_children"]}')


if __name__ == '__main__':
    main()
