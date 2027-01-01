"""Extract vehicle state from recorded 324-byte FH6 Data Out packets."""

import argparse
import base64
import json
import math
import struct
import sys


def decode_packet(packet):
    # Layout reference: https://github.com/viunow/fh6-telemetry/blob/main/src/parser.js
    # shortcut: only the observed 324-byte layout is supported, verify new layouts before adding them.
    if len(packet) != 324:
        raise ValueError(f"unsupported packet length: {len(packet)} (expected 324)")
    active, timestamp = struct.unpack_from("<iI", packet)
    car_id = struct.unpack_from("<i", packet, 212)[0]
    position = struct.unpack_from("<3f", packet, 244)
    rotation = struct.unpack_from("<3f", packet, 56)
    velocity = struct.unpack_from("<3f", packet, 32)
    speed = struct.unpack_from("<f", packet, 256)[0]
    if active not in (0, 1) or car_id < 0:
        raise ValueError("invalid active flag or car ID")
    if not all(math.isfinite(v) for v in (*position, *rotation, *velocity, speed)):
        raise ValueError("non-finite vehicle state")
    if speed < 0:
        raise ValueError("negative speed magnitude")
    return {
        "active": bool(active),
        "timestamp_ms": timestamp,
        "car_id": car_id,
        "position": position,
        "yaw_pitch_roll_radians": rotation,
        "velocity_telemetry": velocity,
        "speed_mps": speed,
    }


def decode_capture(source, destination):
    count = 0
    with open(source, encoding="utf-8") as records:
        with open(destination, "x", encoding="utf-8") as output:
            for line_number, line in enumerate(records, 1):
                try:
                    record = json.loads(line)
                    elapsed = record["elapsed_seconds"]
                    if isinstance(elapsed, bool) or not isinstance(elapsed, (int, float)):
                        raise ValueError("invalid elapsed time")
                    if not math.isfinite(elapsed) or elapsed < 0:
                        raise ValueError("invalid elapsed time")
                    packet = base64.b64decode(record["packet_base64"], validate=True)
                    state = decode_packet(packet)
                    output.write(json.dumps({"elapsed_seconds": elapsed, **state}) + "\n")
                except (ValueError, KeyError, TypeError, OverflowError) as error:
                    raise ValueError(f"line {line_number}: {error}; output is incomplete") from error
                count += 1
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source")
    parser.add_argument("destination")
    args = parser.parse_args()
    try:
        count = decode_capture(args.source, args.destination)
    except (OSError, ValueError) as error:
        print(f"Decode failed: {error}", file=sys.stderr)
        return 1
    print(f"Decoded {count} packets to {args.destination}")
    return 0 if count else 1


if __name__ == "__main__":
    sys.exit(main())
