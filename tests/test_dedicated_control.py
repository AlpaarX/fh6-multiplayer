"""Compile actual control codec and world/spawn glue against deterministic I/O."""
from pathlib import Path
import ctypes
from types import SimpleNamespace
from server.auth import AuthRelay, CONTROL, ACK
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DedicatedControlTests(unittest.TestCase):
    def test_control_state_and_native_policy_lifecycle_for_both_slots(self):
        with tempfile.TemporaryDirectory(prefix='fh6-dedicated-control-') as temporary:
            binary = Path(temporary) / 'control'
            subprocess.run(['clang', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                            '-Wno-unused-function', '-Wno-format', '-I', str(ROOT / 'src'),
                            str(ROOT / 'tests/test_dedicated_control.c'), '-lm', '-o', str(binary)],
                           check=True, capture_output=True, text=True)
            result = subprocess.run([str(binary)], check=True, capture_output=True, text=True)
            self.assertIn('DEDICATED_CONTROL_CODEC_REVISION_NATIVE_STATUS_AND_SERVER_OWNERSHIP=PASS', result.stdout)


    def test_actual_python_server_state_and_native_ack_wire_parity(self):
        with tempfile.TemporaryDirectory(prefix='fh6-control-wire-') as temporary:
            library = Path(temporary) / 'control.so'
            subprocess.run(['clang', '-std=c11', '-O2', '-shared', '-fPIC',
                            '-Wno-format', '-I', str(ROOT / 'src'),
                            str(ROOT / 'tests/test_dedicated_control.c'), '-lm', '-o', str(library)],
                           check=True, capture_output=True, text=True)
            native = ctypes.CDLL(str(library))
            native.dedicated_control_roundtrip.argtypes = [ctypes.c_uint64, ctypes.c_uint64,
                                                           ctypes.c_void_p, ctypes.c_uint, ctypes.c_void_p]
            relay = object.__new__(AuthRelay)
            relay.epoch = 0x1234567890abcdef
            relay.revision = 0x10000000001
            relay.config = SimpleNamespace(spawn=(12., 130., -4., .5), disable_ai=True)
            session = SimpleNamespace(stream=0xfedcba0987654321)
            raw = relay.state(session)
            self.assertEqual(len(raw), CONTROL.size)
            output = ctypes.create_string_buffer(ACK.size)
            self.assertEqual(native.dedicated_control_roundtrip(relay.epoch, session.stream,
                                                                 raw, len(raw), output), 2)
            self.assertEqual(ACK.unpack(output.raw), (b'FH6ACK02', relay.epoch, relay.revision,
                                                      session.stream, 0, 0, 0))
            self.assertEqual(native.dedicated_control_roundtrip(relay.epoch + 1, session.stream,
                                                                 raw, len(raw), output), 0)


if __name__ == '__main__':
    unittest.main()
