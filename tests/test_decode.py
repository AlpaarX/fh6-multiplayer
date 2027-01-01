import base64
import json
import struct
import tempfile
import unittest
from pathlib import Path

from decode import decode_capture, decode_packet


def sample_packet():
    packet = bytearray(324)
    struct.pack_into("<iI", packet, 0, 1, 0xFFFFFFFF)
    struct.pack_into("<3f", packet, 32, 1, 2, 3)
    struct.pack_into("<3f", packet, 56, 0.5, -0.25, 0.125)
    struct.pack_into("<i", packet, 212, 4222)
    struct.pack_into("<4f", packet, 244, -2031.5, 134, -3145.5, 12.5)
    return packet


class DecodeTests(unittest.TestCase):
    def test_vehicle_state(self):
        state = decode_packet(sample_packet())
        self.assertEqual(state, {
            "active": True, "timestamp_ms": 0xFFFFFFFF, "car_id": 4222,
            "position": (-2031.5, 134, -3145.5),
            "yaw_pitch_roll_radians": (0.5, -0.25, 0.125),
            "velocity_telemetry": (1, 2, 3), "speed_mps": 12.5,
        })

    def test_rejects_unsupported_or_invalid_packets(self):
        for length in (0, 232, 323, 325):
            with self.subTest(length=length), self.assertRaises(ValueError):
                decode_packet(bytes(length))
        for offset, fmt, value in [(0, "i", 2), (212, "i", -1),
                                   (244, "f", float("nan")),
                                   (56, "f", float("inf")), (256, "f", -1)]:
            packet = sample_packet()
            struct.pack_into("<" + fmt, packet, offset, value)
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                decode_packet(packet)

    def test_decodes_file_and_preserves_existing_destination(self):
        with tempfile.TemporaryDirectory() as directory:
            source, output = (Path(directory) / name for name in ("raw", "decoded"))
            source.write_text(json.dumps({
                "elapsed_seconds": 0.5,
                "packet_base64": base64.b64encode(sample_packet()).decode(),
            }) + "\n")
            self.assertEqual(decode_capture(source, output), 1)
            self.assertEqual(json.loads(output.read_text())["position"], [-2031.5, 134, -3145.5])
            original = output.read_bytes()
            with self.assertRaises(FileExistsError):
                decode_capture(source, output)
            self.assertEqual(output.read_bytes(), original)

    def test_bad_records_report_line(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "raw"
            for index, record in enumerate(["{", "{}", "null", json.dumps({
                "elapsed_seconds": 0, "packet_base64": "!invalid!",
            }), json.dumps({"elapsed_seconds": float("nan"), "packet_base64": ""}),
                json.dumps({"elapsed_seconds": 10**400, "packet_base64": ""})]):
                source.write_text(record + "\n")
                with self.subTest(record=record), self.assertRaisesRegex(ValueError, "line 1"):
                    decode_capture(source, Path(directory) / str(index))


if __name__ == "__main__":
    unittest.main()
