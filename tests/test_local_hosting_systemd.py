"""Opt-in bridge/service integration using only a temporary loopback server."""
import configparser
import hashlib
import json
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
import unittest

import run_launcher
from server import local_host

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(os.environ.get('FH6_RUN_SYSTEMD_HOSTING_TESTS') == '1',
                     'opt-in: creates and gracefully stops a temporary user service')
class SystemdHostingTests(unittest.TestCase):
    def test_bridge_exit_preserves_server_and_new_bridge_stops_it(self):
        with tempfile.TemporaryDirectory(prefix='fh6-systemd-host-test-') as temporary:
            base = Path(temporary)
            state = local_host.private_directory(base/'launcher')
            runtime = state/'local-server'
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reservation:
                reservation.bind(('127.0.0.1', 0))
                port = reservation.getsockname()[1]
            config = base/'server.ini'
            config.write_text((ROOT/'server/server.example.ini').read_text().replace(
                'port = 20067', f'port = {port}'))
            secrets_file = base/'private.secrets.json'
            secret = os.urandom(16).hex()
            secrets_file.write_text(json.dumps({'schema': 1, 'environment': {'FH6MP_ROOM_KEY': secret}}))
            secrets_file.chmod(0o600)
            unit = 'fh6-local-server-'+hashlib.sha256(str(runtime).encode()).hexdigest()[:16]+'.service'

            def request(bridge, operation):
                parser = configparser.ConfigParser(interpolation=None)
                parser['request'] = dict(schema='1', operation=operation, controller='',
                                         config='Z:'+str(config), secrets_file='Z:'+str(secrets_file))
                with bridge.request.open('w') as stream:
                    parser.write(stream)
                bridge.finish_pending()
                response = configparser.ConfigParser()
                response.read(bridge.response)
                return response['result']

            try:
                bridge = run_launcher.LocalServerBridge(state)
                self.assertEqual(request(bridge, 'check')['state'], 'valid')
                self.assertEqual(request(bridge, 'start')['state'], 'running')
                del bridge  # Launcher bridge lifetime ends; the unit must continue.
                self.assertEqual(subprocess.run(['systemctl', '--user', 'is-active', '--quiet', unit]).returncode, 0)
                with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as query:
                    query.settimeout(2)
                    query.sendto(b'FH6STAT1'+b'q'*16, ('127.0.0.1', port))
                    self.assertEqual(query.recv(1025)[:8], b'FH6INFO1')
                replacement = run_launcher.LocalServerBridge(state)
                self.assertEqual(request(replacement, 'status')['state'], 'running')
                self.assertIn(request(replacement, 'stop')['state'], ('stopping', 'stopped'))
            finally:
                # Capability-based stop targets only this test's private server.
                if runtime.exists():
                    local_host.control(runtime, 'stop')
                    deadline = time.monotonic()+5
                    while local_host.manager_running(runtime) and time.monotonic() < deadline:
                        time.sleep(.03)
                    self.assertFalse(local_host.manager_running(runtime))
                    for name in ('server.log', 'controller.log', 'last-state.json'):
                        path = runtime/name
                        if path.exists():
                            self.assertNotIn(secret, path.read_text())
            deadline = time.monotonic()+3
            while time.monotonic() < deadline:
                if subprocess.run(['systemctl', '--user', 'is-active', '--quiet', unit]).returncode != 0:
                    break
                time.sleep(.03)
            else:
                self.fail('test service remained active after graceful stop')


if __name__ == '__main__':
    unittest.main()
