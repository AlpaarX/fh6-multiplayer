"""Relocate the production native callback and exercise standalone local placement."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class SoloSpawnTests(unittest.TestCase):
    def test_relocated_postphysics_local_only_callback(self):
        subprocess.run(['make', 'build/module_hook.h'], cwd=ROOT, check=True, capture_output=True, text=True)
        with tempfile.TemporaryDirectory(prefix='fh6-solo-spawn-') as directory:
            fixture = Path(directory)/'fixture'
            subprocess.run(['clang', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                            '-pthread', '-I.', '-Isrc', str(ROOT/'tests/test_solo_spawn.c'),
                            '-o', str(fixture)], cwd=ROOT, check=True, capture_output=True, text=True)
            result = subprocess.run([str(fixture)], check=True, capture_output=True, text=True, timeout=10)
            self.assertIn('SOLO_SPAWN_RELOCATED_FIXTURE=PASS', result.stdout)

    def test_host_drain_captures_claimed_completion_before_handoff(self):
        with tempfile.TemporaryDirectory(prefix='fh6-solo-spawn-host-') as directory:
            fixture = Path(directory)/'fixture'
            subprocess.run(['clang', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                            '-Wno-unused-function', '-Isrc', str(ROOT/'tests/test_solo_spawn_host.c'), '-o', str(fixture)],
                           cwd=ROOT, check=True, capture_output=True, text=True)
            result = subprocess.run([str(fixture)], check=True, capture_output=True, text=True, timeout=10)
            self.assertIn('SOLO_SPAWN_HOST_LIFECYCLE=PASS', result.stdout)


if __name__ == '__main__':
    unittest.main()
