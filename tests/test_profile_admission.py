"""Admission checks execute the production header against failed Win32 reads."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ProfileAdmissionTests(unittest.TestCase):
    def test_optional_required_malformed_and_unreadable_profile_states(self):
        with tempfile.TemporaryDirectory(prefix='fh6-profile-admission-') as directory:
            binary = Path(directory) / 'admission'
            subprocess.run(['clang', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                            '-I', str(ROOT / 'src'), str(ROOT / 'tests/test_profile_admission.c'),
                            '-o', str(binary)], check=True, capture_output=True, text=True)
            result = subprocess.run([str(binary)], check=True, capture_output=True, text=True)
            self.assertIn('PROFILE_ADMISSION_FAILURES_AND_HANDLE_LIFETIMES=PASS', result.stdout)
            self.assertIn('NETWORK_REFUSED=server-profile-state-unreadable', result.stdout)
            self.assertIn('NETWORK_REFUSED=server-profile-invalid-requirement', result.stdout)
            self.assertNotIn('restart_with_server_profile=yes', result.stdout)


if __name__ == '__main__':
    unittest.main()
