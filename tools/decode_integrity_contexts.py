#!/usr/bin/env python3
"""Decode one build-specific exception handler from saved perf samples only.

This is not a general stack unwinder. R14 holds EXCEPTION_POINTERS after the
validated handler prologue. Every dereference stays within the same captured
stack. Structure offsets were compile-checked against local Wine Windows headers.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import struct

BASE = 0x140000000
HANDLER_BODY = (0x53D92AA, 0x53DAE00)
CALLBACK = (0x53FDA10, 0x5400FF1)


def decode(sample, line_number, object_address=None):
    regs = [int(value, 16) for value in sample["regs"]]
    rva = int(sample["ip"], 16) - BASE
    if not HANDLER_BODY[0] <= rva < HANDLER_BODY[1]:
        return None
    if len(regs) < 24 or int(sample["ip"], 16) != regs[8]:
        raise ValueError("sample IP and captured register IP differ")
    if regs[6] != regs[7] + 0x100:
        raise ValueError("handler frame-register relationship unavailable")
    stack = bytes.fromhex(sample["stack"])
    sp = regs[7]

    def read(address, size):
        offset = address - sp
        if not 0 <= offset <= len(stack) - size:
            raise ValueError("address outside this sample's captured stack")
        return stack[offset:offset + size]

    def qword(address):
        return struct.unpack("<Q", read(address, 8))[0]

    record, context = struct.unpack("<QQ", read(regs[22], 16))
    code = struct.unpack("<I", read(record, 4))[0]
    address = qword(record + 0x10)
    rip = qword(context + 0xF8)
    interrupted_rsp = qword(context + 0x98)
    result = {
        "record_line": line_number,
        "tid": sample["tid"],
        "handler_pc_rva": hex(rva),
        "handler_return_pc": hex(qword(sp + 0x558)),
        "exception_code": hex(code),
        "exception_address": hex(address),
        "context_rip": hex(rip),
        "context_rsp": hex(interrupted_rsp),
        "exception_in_callback": BASE + CALLBACK[0] <= address < BASE + CALLBACK[1],
        "context_in_callback": BASE + CALLBACK[0] <= rip < BASE + CALLBACK[1],
    }
    if object_address is not None:
        offsets = {"rcx": 0x80, "rdx": 0x88, "rbx": 0x90,
                   "rbp": 0xA0, "rsi": 0xA8, "rdi": 0xB0,
                   **{f"r{i}": 0xB8 + (i - 8) * 8 for i in range(8, 16)}}
        result["object_registers"] = [name for name, offset in offsets.items()
                                      if qword(context + offset) == object_address]
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--object", type=lambda value: int(value, 0))
    args = parser.parse_args()
    rows, failures = [], Counter()
    samples = 0
    with args.input.open() as recording:
        for line_number, line in enumerate(recording, 1):
            sample = json.loads(line)
            if "ip" not in sample or "regs" not in sample:
                continue
            samples += 1
            try:
                row = decode(sample, line_number, args.object)
                if row is not None:
                    rows.append(row)
            except (ValueError, IndexError, KeyError) as error:
                failures[str(error)] += 1
    counts = Counter(row["exception_code"] for row in rows)
    summary = {
        "input": str(args.input), "samples": samples,
        "decoded_handler_contexts": len(rows), "unavailable": dict(failures),
        "exception_codes": dict(counts),
        "exception_in_callback": sum(row["exception_in_callback"] for row in rows),
        "context_in_callback": sum(row["context_in_callback"] for row in rows),
        "object_register_matches": sum(bool(row.get("object_registers")) for row in rows),
        "limits": "Build-specific saved-stack decode; no generic unwind. Counts are sampled states, not numbers of distinct exceptions. Zero callback hits do not prove inactivity. Context RIP can have been changed by the handler.",
    }
    args.output.write_text(json.dumps({**summary, "rows": rows}, indent=2) + "\n")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
