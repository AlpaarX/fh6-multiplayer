import base64
import json
import socket
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from capture import capture


SCRIPT = Path(__file__).resolve().parents[1] / "tools/capture.py"


def unused_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


class CaptureTests(unittest.TestCase):
    def test_records_datagrams_on_loopback(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "route.jsonl"
            port = unused_port()
            with subprocess.Popen(
                [sys.executable, str(SCRIPT), str(output), "--port", str(port),
                 "--seconds", "1"], stdout=subprocess.PIPE,
                stderr=subprocess.PIPE, text=True,
            ) as process:
                try:
                    ready = process.stdout.readline()
                    self.assertIn("Listening on 127.0.0.1:", ready)
                    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
                        sender.sendto(b"", ("127.0.0.1", port))
                        sender.sendto(b"\x00\xffsample", ("127.0.0.1", port))
                    _, errors = process.communicate(timeout=5)
                    self.assertEqual(process.returncode, 0, errors)
                finally:
                    if process.poll() is None:
                        process.kill()
                        process.communicate()
            rows = [json.loads(line) for line in output.read_text().splitlines()]
            self.assertEqual(len(rows), 1)
            self.assertEqual(base64.b64decode(rows[0]["packet_base64"]), b"\x00\xffsample")
            self.assertGreaterEqual(rows[0]["elapsed_seconds"], 0)

    def test_existing_capture_is_preserved(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "route.jsonl"
            output.write_text("existing capture\n")
            with self.assertRaises(FileExistsError):
                capture(output, unused_port(), 0.01)
            self.assertEqual(output.read_text(), "existing capture\n")

    def test_invalid_settings_and_no_telemetry(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "route.jsonl"
            for port, seconds in [(0, 1), (65536, 1), (20066, 0),
                                  (20066, float("nan")), (20066, float("inf"))]:
                with self.subTest(port=port, seconds=seconds):
                    with self.assertRaises(ValueError):
                        capture(output, port, seconds)
            result = subprocess.run(
                [sys.executable, str(SCRIPT), str(output), "--port", str(unused_port()),
                 "--seconds", "0.01"],
                capture_output=True, text=True, timeout=5,
            )
            self.assertEqual(result.returncode, 1)
            self.assertIn("No telemetry received", result.stderr)


if __name__ == "__main__":
    unittest.main()
