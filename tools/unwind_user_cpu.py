#!/usr/bin/env python3
"""Bounded offline x64 PE unwind of this investigation's perf stack samples.

Uses only captured user registers/stack and saved PE unwind metadata. No target
process is opened. Unsupported metadata or missing stack bytes stop the walk.
Semantics follow matching Wine ntdll/unwind.c RtlVirtualUnwind2; epilogues are
deliberately rejected instead of guessed. Stack-word searches are not walks.
"""
import argparse
import bisect
import hashlib
import json
from pathlib import Path
import struct

BASE = 0x140000000
IMAGE_SIZE = 0xB3C0000
PERF_TO_WINDOWS = [0, 2, 3, 1, 7, 6, 4, 5, *range(16, 24)]


class UnwindStop(Exception):
    pass


class SavedImage:
    def __init__(self, text, rdata, pdata):
        self.text, self.rdata, self.pdata = text, rdata, pdata
        self.entries = list(struct.iter_unpack("<III", pdata[:len(pdata) // 12 * 12]))
        self.entries = [(s, e, u) for s, e, u in self.entries if 0x1000 <= s < e <= IMAGE_SIZE]
        self.entries.sort()
        self.starts = [e[0] for e in self.entries]
        self.used = {}

    def read(self, rva, count):
        for base, data in ((0x1000, self.text), (0x639C000, self.rdata), (0xAC00000, self.pdata)):
            offset = rva - base
            if 0 <= offset and offset + count <= len(data):
                result = data[offset:offset + count]
                self.used[rva, count] = result
                return result
        raise UnwindStop(f"uncaptured image bytes at RVA {rva:#x}")

    def function(self, pc):
        rva = pc - BASE
        index = bisect.bisect_right(self.starts, rva) - 1
        if index >= 0 and self.entries[index][0] <= rva < self.entries[index][1]:
            return self.entries[index]
        return None


def unwind_frame(image, pc, registers, stack_read):
    regs = registers.copy()
    function = image.function(pc)
    if function is None:
        return stack_read(regs[4]), {**regs, 4: regs[4] + 8}, None
    original = function
    # This implementation does not interpret epilogues. Reject the common
    # stack-adjust/pop/return starts, including the sampled instruction itself.
    code = image.read(pc - BASE, 8)
    if code[0] in (0xC2, 0xC3, 0x58, 0x59, 0x5A, 0x5B, 0x5D, 0x5E, 0x5F) \
            or (code[0] == 0x41 and 0x58 <= code[1] <= 0x5F) \
            or code[:3] in (b"\x48\x83\xc4", b"\x48\x81\xc4", b"\x48\x8d\x65"):
        raise UnwindStop("epilogue instruction: not supported")
    chained = False
    for _ in range(16):
        begin, end, unwind = function
        if unwind & 1:
            function = struct.unpack("<III", image.read(unwind & ~1, 12))
            continue
        header = image.read(unwind, 4)
        version, flags = header[0] & 7, header[0] >> 3
        prologue, count = header[1:3]
        frame_reg, frame_offset = header[3] & 15, header[3] >> 4
        if version not in (1, 2):
            raise UnwindStop(f"unsupported unwind version {version}")
        codes = image.read(unwind + 4, ((count + 1) & ~1) * 2)
        frame = regs[frame_reg] - frame_offset * 16 if frame_reg else regs[4]
        offset = pc - BASE - begin if begin <= pc - BASE < begin + prologue else 0xFFFFFFFF
        i = 0
        while i < count:
            at, packed = codes[2*i:2*i+2]
            op, info = packed & 15, packed >> 4
            lengths = {0: 1, 1: 3 if info else 2, 2: 1, 3: 1, 4: 2, 5: 3, 6: 2, 8: 2, 9: 3}
            if op not in lengths or (op == 6 and version != 2):
                raise UnwindStop(f"unsupported unwind opcode {op}")
            length = lengths[op]
            if i + length > count:
                raise UnwindStop("truncated unwind operation")
            extra = codes[2*i+2:2*(i+length)]
            if offset >= at:
                if op == 0:
                    regs[info] = stack_read(regs[4]); regs[4] += 8
                elif op == 1:
                    regs[4] += int.from_bytes(extra, "little") * (1 if info else 8)
                elif op == 2:
                    regs[4] += (info + 1) * 8
                elif op == 3:
                    regs[4] = frame
                elif op in (4, 5):
                    displacement = int.from_bytes(extra, "little") * (8 if op == 4 else 1)
                    regs[info] = stack_read(frame + displacement)
                # XMM save operations do not affect the integer context used here.
            i += length
        if not flags & 4:
            return stack_read(regs[4]), {**regs, 4: regs[4] + 8}, original
        function = struct.unpack("<III", image.read(unwind + 4 + len(codes), 12))
        chained = True
    raise UnwindStop("unwind chain depth limit")


def walk(image, sample):
    perf_regs = [int(v, 16) for v in sample["regs"]]
    regs = {i: perf_regs[index] for i, index in enumerate(PERF_TO_WINDOWS)}
    pc = int(sample["ip"], 16)
    stack_base, stack = regs[4], bytes.fromhex(sample["stack"])
    if pc != perf_regs[8]:
        return [], "sample IP and user-context IP differ"

    def read_stack(address):
        offset = address - stack_base
        if offset < 0 or offset + 8 > len(stack):
            raise UnwindStop(f"outside sampled stack at {address:#x}")
        return struct.unpack_from("<Q", stack, offset)[0]

    frames = []
    for _ in range(64):
        if not BASE <= pc < BASE + IMAGE_SIZE:
            return frames, f"left game image at {pc:#x}"
        function = image.function(pc)
        frames.append({"rva": hex(pc - BASE), "rsp": hex(regs[4]),
                       "function": [hex(x) for x in function] if function else None,
                       "registers": {str(k): hex(v) for k, v in regs.items()}})
        previous_sp = regs[4]
        try:
            pc, regs, _ = unwind_frame(image, pc, regs, read_stack)
        except UnwindStop as error:
            return frames, str(error)
        if regs[4] <= previous_sp:
            return frames, "stack did not advance"
    return frames, "frame limit"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("samples", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--snapshot-dir", type=Path, default=Path("/tmp"))
    args = parser.parse_args()
    blobs = [(args.snapshot_dir / f"fh6-callers-{name}.bin").read_bytes()
             for name in ("text", "rdata", "pdata")]
    assert hashlib.sha256(blobs[0]).hexdigest() == "73e28f90ca2670a52cc21f6d124b672119d5475f47999afc519c1a7858772ed5"
    image = SavedImage(*blobs)
    records = []
    for index, line in enumerate(args.samples.read_text().splitlines()):
        sample = json.loads(line)
        frames, stop = walk(image, sample)
        records.append({"sample": index, "tid": sample["tid"], "frames": frames, "stop": stop})
    result = {"source": str(args.samples), "records": records,
              "used_image_ranges": [{"rva": hex(r), "size": n, "bytes": value.hex()}
                                    for (r, n), value in sorted(image.used.items())]}
    args.output.write_text(json.dumps(result, indent=2) + "\n")
    for record in records:
        if record["frames"]:
            print("sample", record["sample"], "TID", record["tid"],
                  " -> ".join(f["rva"] for f in record["frames"]), "STOP", record["stop"])


if __name__ == "__main__":
    main()
