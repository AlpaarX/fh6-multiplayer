#!/usr/bin/env python3
"""Observe native car-loading requests through an O_RDONLY Linux handle.

No injection, debugger, native calls, suspension, or game-memory writes.
This build-specific observer does not retain game objects; concurrent deletion
can make a sample unavailable. Polling cannot capture every short-lived state.
"""
import argparse
import datetime
import json
import os
from pathlib import Path
import struct
import time

BASE = 0x140000000


def start_ticks(pid):
    return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[19]


class Reader:
    def __init__(self, pid):
        self.pid = pid
        self.start = start_ticks(pid)
        self.fd = os.open(f"/proc/{pid}/mem", os.O_RDONLY)

    def read(self, address, size):
        if not 0x10000 <= address < 0x800000000000 or not 0 < size <= 0x10000:
            raise ValueError("read outside bounded address/size range")
        data = os.pread(self.fd, size, address)
        if len(data) != size:
            raise ValueError("short memory read")
        return data

    def q(self, address):
        return struct.unpack("<Q", self.read(address, 8))[0]

    def validate(self):
        pe = BASE + struct.unpack("<I", self.read(BASE + 0x3c, 4))[0]
        if self.read(BASE, 2) != b"MZ" or self.read(pe, 4) != b"PE\0\0":
            raise ValueError("unexpected executable base")
        if struct.unpack("<I", self.read(pe + 8, 4))[0] != 0x6aba8552:
            raise ValueError("unsupported PE timestamp")
        if struct.unpack("<I", self.read(pe + 0x50, 4))[0] != 0xb3c0000:
            raise ValueError("unsupported image size")
        app = self.q(BASE + 0xa82a8c0)
        simulation = self.q(self.q(app + 0x1d0) + 0x20)
        vt = self.q(simulation)
        if vt != BASE + 0x64b0cf0 or self.q(vt + 0x78) != BASE + 0x9526b0:
            raise ValueError("active simulation/factory mismatch")
        manager = self.q(BASE + 0xa8ab268)
        if self.q(manager) != BASE + 0x6b86270:
            raise ValueError("loader manager vtable mismatch")
        if self.read(BASE + 0x31cf327, 5) != bytes.fromhex("f3 0f 10 4f 24"):
            raise ValueError("airbreak must be OFF")
        if self.q(BASE + 0x7175d30) != BASE + 0x53fda10:
            raise ValueError("integrity callback is not original")
        return manager, simulation

    def snapshot(self, manager):
        bounds = self.read(manager + 0x50, 24)
        begin, end, capacity = struct.unpack("<QQQ", bounds)
        if not begin <= end <= capacity or (end - begin) % 8 or capacity - begin > 0x10000:
            raise ValueError("loader queue bounds changed/invalid")
        entries = self.read(begin, end - begin) if end != begin else b""
        tasks = []
        for (task,) in struct.iter_unpack("<Q", entries):
            data = self.read(task, 0xe8)
            if struct.unpack_from("<Q", data)[0] != BASE + 0x6b861f0:
                raise ValueError("task changed/type mismatch")
            model = struct.unpack_from("<Q", data, 0x28)[0]
            state = struct.unpack_from("<I", data, 0x20)[0]
            vt = self.q(model)
            info = self.q(model + 0x2e0)
            description = self.read(info, 0x430)
            length, capacity = struct.unpack_from("<QQ", description, 0x320)
            name = None
            if length <= 96 and length <= capacity:
                source = info + 0x310 if capacity <= 15 else self.q(info + 0x310)
                name = self.read(source, length).decode("ascii", "replace") if length else ""
            tasks.append({"task": hex(task), "model": hex(model), "model_vtable_rva": hex(vt - BASE),
                          "state": state, "flags": list(data[0x18:0x1a]),
                          "registered_flag": self.read(model + 0x300, 1)[0],
                          "context": hex(struct.unpack_from("<Q", data, 0x38)[0]),
                          "end_flags": list(data[0xe0:0xe7]), "name": name,
                          "car_id": struct.unpack_from("<I", description)[0],
                          "handle_index": struct.unpack_from("<H", description, 0x304)[0],
                          "handle_kind": struct.unpack_from("<H", description, 0x306)[0],
                          "handle_generation": struct.unpack_from("<I", description, 0x308)[0],
                          "creation_position": struct.unpack_from("<4f", description, 0x3f0),
                          "creation_position_override": description[0x422]})
            if self.read(task, 8) != data[:8] or self.q(task + 0x28) != model:
                raise ValueError("task changed during sample")
        if self.read(manager + 0x50, 24) != bounds:
            raise ValueError("queue changed during sample")
        return tasks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pid", type=int, required=True)
    parser.add_argument("--seconds", type=float, default=30)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if not 0 < args.seconds <= 600:
        parser.error("--seconds must be in (0, 600]")
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
    output = args.output or Path(__file__).resolve().parents[1] / "recordings" / f"spawn-loading-watch-{stamp}.jsonl"
    reader = Reader(args.pid)
    try:
        manager, simulation = reader.validate()
        with output.open("x") as stream:
            def emit(record):
                stream.write(json.dumps(record, allow_nan=False) + "\n")
                stream.flush()
            emit({"event": "start", "pid": args.pid, "start_ticks": reader.start,
                  "mode": "O_RDONLY", "manager": hex(manager), "simulation": hex(simulation),
                  "requested_seconds": args.seconds, "poll_seconds": 0.05})
            print(f"READ-ONLY recorder active: {output}", flush=True)
            start = time.monotonic()
            previous = None
            samples = skipped = changes = 0
            while time.monotonic() - start < args.seconds:
                if start_ticks(args.pid) != reader.start:
                    raise ValueError("process identity changed")
                try:
                    if reader.q(BASE + 0xa8ab268) != manager:
                        raise ValueError("loader manager changed")
                    tasks = reader.snapshot(manager)
                    samples += 1
                    if tasks != previous:
                        emit({"event": "queue", "elapsed": round(time.monotonic() - start, 3), "tasks": tasks})
                        previous = tasks
                        changes += 1
                except (OSError, ValueError) as error:
                    skipped += 1
                    if skipped <= 5:
                        emit({"event": "sample_unavailable", "reason": str(error)})
                time.sleep(0.05)
            reader.validate()
            if not samples:
                raise ValueError("no consistent queue samples were captured")
            result = {"event": "complete", "samples": samples, "skipped": skipped, "changes": changes,
                      "elapsed": round(time.monotonic() - start, 3)}
            emit(result)
            print(json.dumps(result), flush=True)
    finally:
        os.close(reader.fd)


if __name__ == "__main__":
    main()
