#!/usr/bin/env python3
"""Read-only checks of the traced creation/removal graph for this game build.

A passing audit confirms code/layout evidence, not authorization or safety for
native calls. This program cannot inject, spawn, remove, or modify game memory.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct

from watch_spawn_loading import BASE, Reader


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pid", type=int, required=True)
    parser.add_argument("--player", type=lambda value: int(value, 0), required=True)
    parser.add_argument("--snapshot", type=Path, default=Path("/tmp/fh6-callers-text.bin"))
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    snapshot = args.snapshot.read_bytes()
    if hashlib.sha256(snapshot).hexdigest() != "73e28f90ca2670a52cc21f6d124b672119d5475f47999afc519c1a7858772ed5":
        raise ValueError("saved text snapshot hash mismatch")
    reader = Reader(args.pid)
    try:
        manager, simulation = reader.validate()
        app = reader.q(BASE + 0xa82a8c0)
        player = args.player
        checks = []

        def pointer(label, location, expected):
            actual = reader.q(location)
            checks.append({"check": label, "address": hex(location),
                           "expected": hex(expected), "actual": hex(actual), "match": actual == expected})
            if actual != expected:
                raise ValueError(f"{label}: pointer mismatch")
            return actual

        def code(label, rva, size):
            saved = snapshot[rva - 0x1000:rva - 0x1000 + size]
            actual = reader.read(BASE + rva, size)
            match = len(saved) == size and actual == saved
            checks.append({"check": label, "rva": hex(rva), "size": size,
                           "sha256": hashlib.sha256(actual).hexdigest(), "match": match})
            if not match:
                raise ValueError(f"{label}: live code differs from saved trace")

        pointer("player vehicle type", player, BASE + 0x64a3d38)
        pointer("player simulation", player + 0x9450, simulation)
        simulation_vtable = reader.q(simulation)
        pointer("individual creation", simulation_vtable + 0x78, BASE + 0x9526b0)
        pointer("individual removal", simulation_vtable + 0x88, BASE + 0x9688c0)
        pointer("removal preprocessor", simulation_vtable + 0x1e0, BASE + 0x29b9f50)
        pointer("vehicle shutdown", BASE + 0x64a3d38 + 0x40, BASE + 0x8f83b0)
        pointer("application update", reader.q(app) + 0x110, BASE + 0xeca570)
        info = reader.q(player + 0x2e0)
        pointer("owned creation descriptor alias", player + 0x2d8, info)

        # Include whole traced functions where their complete boundaries were
        # established. Unwind entries can describe only part of a function.
        for label, rva, size in (
            ("factory body", 0x9526b0, 0x145),
            ("simulation removal override", 0x9688c0, 0x46),
            ("simulation removal base", 0x29c37f0, 0x4a),
            ("complete removal preprocessor", 0x29b9f50, 0xbb),
            ("vehicle shutdown override", 0x8f83b0, 0x4d),
            ("model physics/scene shutdown", 0x2acd080, 0x1dd),
            ("creation copy entry", 0x29849e0, 32),
            ("creation destructor entry", 0x2987b10, 32),
            ("application update entry", 0x2a83760, 32),
            ("application calls base update", 0xeca828, 5),
            ("application calls loader processing", 0x2a83d39, 5),
        ):
            code(label, rva, size)

        descriptor = reader.read(info, 0x6e0)
        fields = {hex(offset): descriptor[offset:offset + 16].hex(" ")
                  for offset in (0x300, 0x350, 0x360, 0x370, 0x3f0, 0x400, 0x410, 0x420)}
        # Revalidate roots/aliases at the end; read-only snapshots do not pin
        # lifetimes and still cannot exclude allocator address reuse.
        if reader.validate() != (manager, simulation) or reader.q(BASE + 0xa82a8c0) != app:
            raise ValueError("native roots changed during audit")
        pointer("descriptor alias unchanged", player + 0x2e0, info)
        result = {"pid": args.pid, "start_ticks": reader.start, "mode": "O_RDONLY",
                  "application": hex(app), "simulation": hex(simulation), "player": hex(player),
                  "creation_info": hex(info), "checks": checks, "checks_passed": len(checks),
                  "descriptor_fields_for_investigation": fields,
                  "native_calls_performed": 0, "ready_for_live_spawn": False,
                  "remaining": ["non-player parameter semantics", "ownership across completion and removal",
                                "fixture-validated command delivery in application update"]}
        with args.output.open("x") as stream:
            json.dump(result, stream, indent=2)
            stream.write("\n")
        print(json.dumps({"checks_passed": len(checks), "native_calls_performed": 0,
                          "ready_for_live_spawn": False, "output": str(args.output)}))
    finally:
        os.close(reader.fd)


if __name__ == "__main__":
    main()
