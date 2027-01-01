"""Record local Data Out datagrams without assuming a game packet layout."""

import argparse
import base64
import json
import math
import socket
import sys
import time
from pathlib import Path


def capture(output, port, seconds):
    if not 1 <= port <= 65535 or not math.isfinite(seconds) or seconds <= 0:
        raise ValueError("port must be 1–65535 and seconds must be finite and positive")
    count = 0
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as receiver:
        receiver.bind(("127.0.0.1", port))
        # Exclusive creation protects previously captured routes.
        with Path(output).open("x", encoding="utf-8") as stream:
            start = time.monotonic()
            deadline = start + seconds
            print(f"Listening on 127.0.0.1:{receiver.getsockname()[1]}", flush=True)
            while (remaining := deadline - time.monotonic()) > 0:
                receiver.settimeout(remaining)
                try:
                    packet, _ = receiver.recvfrom(65535)
                except socket.timeout:
                    break
                if not packet:
                    continue
                stream.write(json.dumps({
                    "elapsed_seconds": time.monotonic() - start,
                    "packet_base64": base64.b64encode(packet).decode("ascii"),
                }) + "\n")
                count += 1
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--port", type=int, default=20066)
    parser.add_argument("--seconds", type=float, default=60)
    args = parser.parse_args()
    try:
        count = capture(args.output, args.port, args.seconds)
    except (OSError, ValueError) as error:
        print(f"Capture failed: {error}", file=sys.stderr)
        return 1
    print(f"Captured {count} packets to {args.output}")
    if not count:
        print("No telemetry received; check in-game Data Out settings.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
