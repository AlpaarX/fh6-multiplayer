"""Owner diagnostic exports never forward arbitrary local log content."""
import json
import os
from pathlib import Path
import socket
import stat
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

from server import diagnostics as d

ROOT = Path(__file__).resolve().parents[1]


class DiagnosticsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.log = self.root/'private-log.txt'

    def events(self, *items):
        self.log.write_text('\n'.join(json.dumps(item) for item in items)+'\n')

    def test_allowlist_redacts_identifiers_addresses_keys_and_untrusted_text(self):
        secret = 'DO-NOT-EXPORT-private-token-or-path'
        session = '1234567890abcdef'
        self.events(dict(event='server_ready', session=session, bind=secret, port=20067,
                         protocol=2, mode='authenticated', room_key=secret),
                    dict(event='membership_changed', session=session, players=2, name=secret),
                    dict(event='configuration_error', message=secret),
                    dict(event='arbitrary', message=secret),
                    dict(event='server_stopped', session=session, players=0))
        report = d.summarize([self.log])
        rendered = json.dumps(report)
        self.assertNotIn(secret, rendered)
        self.assertNotIn(session, rendered)
        self.assertNotIn(str(self.log), rendered)
        self.assertEqual(report['runs'], [dict(id=1, source=1, ready=True, stopped=True,
                                               last_players=0, protocol=2, mode='authenticated')])
        self.assertEqual(report['sources'][0]['ignored_lines'], 1)
        self.assertEqual(report['issues'][0]['code'], 'configuration_error')
        self.assertEqual(report['live_health'], 'not-probed')

    def test_malformed_and_duplicate_json_ignored_without_type_coercion(self):
        self.log.write_bytes(b'not json\n{"event":"server_ready","event":"udp_send_failed"}\n' +
                            b'{"event":[]}\n{"event":"membership_changed","session":"1234567890abcdef","players":true}\n' +
                            b'\xff\n' + b'x'*(d.MAX_LINE+1)+b'\n')
        report = d.summarize([self.log])
        self.assertEqual(report['sources'][0]['ignored_lines'], 5)
        self.assertIsNone(report['runs'][0]['last_players'])
        self.assertEqual(report['events'], {'membership_changed': 1})

    def test_new_output_only_and_private_permissions(self):
        self.events(dict(event='configuration_valid'))
        report = d.summarize([self.log])
        output = self.root/'report.json'
        d.write_report(output, report)
        self.assertEqual(json.loads(output.read_text()), report)
        if os.name == 'posix':
            self.assertEqual(stat.S_IMODE(output.stat().st_mode), 0o600)
        before = self.log.read_bytes()
        with self.assertRaises(d.DiagnosticError):
            d.write_report(self.log, report)
        self.assertEqual(self.log.read_bytes(), before)
        with self.assertRaises(d.DiagnosticError):
            d.write_report(output, report)

    def test_bounds_and_nonregular_inputs(self):
        self.events(dict(event='server_ready'))
        with patch.object(d, 'MAX_BYTES', 1):
            with self.assertRaises(d.DiagnosticError): d.summarize([self.log])
        with patch.object(d, 'MAX_LINES', 0):
            with self.assertRaises(d.DiagnosticError): d.summarize([self.log])
        with self.assertRaises(d.DiagnosticError): d.summarize([])
        with self.assertRaises(d.DiagnosticError): d.summarize([self.log]*9)
        with self.assertRaises(d.DiagnosticError): d.summarize([self.root])
        if os.name == 'posix':
            fifo = self.root/'fifo'
            os.mkfifo(fifo)
            with self.assertRaises(d.DiagnosticError): d.summarize([fifo])
            link = self.root/'symlink'
            link.symlink_to(self.log)
            with self.assertRaises(d.DiagnosticError): d.summarize([link])

    def test_duplicate_files_and_session_bound(self):
        self.events(dict(event='server_ready', session='1234567890abcdef'),
                    dict(event='server_ready', session='abcdef1234567890'))
        with self.assertRaises(d.DiagnosticError): d.summarize([self.log, self.log])
        with patch.object(d, 'MAX_RUNS', 1):
            with self.assertRaises(d.DiagnosticError): d.summarize([self.log])

    def test_cli_errors_do_not_leak_paths_and_inputs_unchanged(self):
        missing = self.root/'private-secret-DO-NOT-EXPORT'
        result = subprocess.run([sys.executable, '-m', 'server.diagnostics', '--log', str(missing),
                                 '--output', str(self.root/'out.json')], cwd=ROOT, capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)
        self.assertNotIn('DO-NOT-EXPORT', result.stdout+result.stderr)
        self.events(dict(event='udp_send_failed'))
        before = self.log.read_bytes()
        result = subprocess.run([sys.executable, '-m', 'server.diagnostics', '--log', str(self.log),
                                 '--output', str(self.root/'out.json')], cwd=ROOT, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.log.read_bytes(), before)
        self.assertEqual(json.loads((self.root/'out.json').read_text())['issues'][0]['code'], 'udp_send_failed')

    def test_real_server_start_stop_log_is_supported(self):
        config = self.root/'server.ini'
        config.write_text((ROOT/'server/server.example.ini').read_text())
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reservation:
            reservation.bind(('127.0.0.1', 0))
            port = reservation.getsockname()[1]
        with self.log.open('w') as stream:
            child = subprocess.Popen([sys.executable, '-m', 'server', '--config', str(config), '--port', str(port)],
                                     cwd=ROOT, env=dict(os.environ, FH6MP_ROOM_KEY='12'*16),
                                     stdout=stream, stderr=stream, text=True)
        try:
            deadline = time.monotonic()+3
            while time.monotonic() < deadline and 'server_ready' not in self.log.read_text():
                if child.poll() is not None:
                    break
                time.sleep(.01)
            self.assertIn('server_ready', self.log.read_text())
        finally:
            if child.poll() is None:
                child.terminate()
            child.wait(timeout=5)
        self.assertEqual(child.returncode, 0, self.log.read_text())
        report = d.summarize([self.log])
        self.assertTrue(report['runs'][0]['ready'])
        self.assertTrue(report['runs'][0]['stopped'])
        self.assertEqual(report['runs'][0]['mode'], 'dedicated-legacy')
        self.assertEqual(report['issues'], [])


if __name__ == '__main__':
    unittest.main()
