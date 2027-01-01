"""Offline private provisioning, real protocol admission and native credential codec."""
import configparser
from contextlib import redirect_stderr, redirect_stdout
import hashlib
import hmac
import io
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

from server import setup
from server.auth import ACCEPT, HELLO, SUPPORTED_BUILD
from server.config import load_config
from server.local_host import load_settings
from server.players import load_players
from server.runtime import run

ROOT = Path(__file__).resolve().parents[1]


class SetupTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='fh6-server-setup-test-')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.destination = self.root/'instance'

    def generated(self, **kwargs):
        setup.create_instance(self.destination, **kwargs)
        environment = json.loads((self.destination/'server.secrets.json').read_text())['environment']
        return load_config(self.destination/'server.private.ini', environ=environment), environment

    def credentials(self, index):
        parser = configparser.ConfigParser()
        parser.read(self.destination/f'player-{index}/server-auth.ini')
        return parser['authentication']

    def test_generated_private_files_validate_and_have_distinct_keys(self):
        before = dict(os.environ)
        config, environment = self.generated(name='My private server', address='play.example.test',
                                              bind='0.0.0.0', port=25123,
                                              disable_ai=True, spawn=(1., 100., 2., .5))
        self.assertEqual(dict(os.environ), before)
        self.assertEqual((config.schema, config.mode, config.bind, config.port), (2, 'authenticated', '0.0.0.0', 25123))
        self.assertEqual(config.spawn, (1., 100., 2., .5))
        self.assertTrue(config.disable_ai)
        players = load_players(self.destination/'players.private.json', environment)
        self.assertEqual(len(players), 2)
        self.assertEqual(len(set(environment.values())), 2)
        for index in (1, 2):
            credential = self.credentials(index)
            player = players[bytes.fromhex(credential['identity'])]
            self.assertEqual(player.key.hex(), credential['key'])
            self.assertEqual((credential['server'], credential['port']), ('play.example.test', '25123'))
            self.assertTrue(any(player.key))
        selected, loaded = load_settings(self.destination/'server.private.ini', self.destination/'server.secrets.json')
        self.assertEqual(selected.mode, 'authenticated')
        self.assertTrue(set(environment.items()) <= set(loaded.items()))
        self.assertFalse((self.destination/'data').exists())
        if os.name != 'nt':
            for path in (self.destination, *self.destination.rglob('*')):
                self.assertEqual(path.stat().st_mode & 0o777, 0o700 if path.is_dir() else 0o600)

    def test_generated_credentials_pass_actual_launcher_codec(self):
        self.generated(address='Play.Example.test')
        source = self.root/'codec.c'
        source.write_text('''#include <stdio.h>
#include "src/launcher/server_credentials.h"
int main(int argc,char **argv) {
    char bytes[513];LauncherCredentials value={0};
    if(argc!=3)return 9;FILE *f=fopen(argv[1],"rb");if(!f)return 8;
    size_t count=fread(bytes,1,sizeof(bytes),f);fclose(f);
    int ok=launcher_credentials_read(bytes,count,argv[2],20067,&value);
    launcher_credentials_clear(bytes,sizeof(bytes));launcher_credentials_clear(&value,sizeof(value));
    return ok ? 0:1;
}
''')
        executable = self.root/'codec'
        subprocess.run(['cc', '-std=c11', '-I', str(ROOT), str(source), '-o', str(executable)], check=True, capture_output=True)
        for index in (1, 2):
            path = self.destination/f'player-{index}/server-auth.ini'
            self.assertEqual(subprocess.run([str(executable), str(path), 'Play.Example.test']).returncode, 0)
            self.assertEqual(subprocess.run([str(executable), str(path), '127.0.0.1']).returncode, 1)

    def test_real_generated_server_authenticates_both_players(self):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reservation:
            reservation.bind(('127.0.0.1', 0))
            port = reservation.getsockname()[1]
        config, environment = self.generated(port=port)
        stop = threading.Event()
        errors = []
        def server():
            try:
                run(config, stop)
            except Exception as error:
                errors.append(type(error).__name__)
        # Registry reload uses process env: patch only inside this owned test server.
        with patch.dict(os.environ, environment), redirect_stdout(io.StringIO()):
            worker = threading.Thread(target=server)
            worker.start()
            try:
                slots = set()
                for index in (1, 2):
                    credential = self.credentials(index)
                    key = bytes.fromhex(credential['key'])
                    hello = HELLO.pack(b'FH6HEL02', bytes.fromhex(credential['identity']), os.urandom(16), 2, SUPPORTED_BUILD)
                    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
                        client.settimeout(.1)
                        deadline = time.monotonic()+3
                        challenge = None
                        while time.monotonic() < deadline:
                            client.sendto(hello, ('127.0.0.1', port))
                            try:
                                challenge = client.recv(2048)
                                break
                            except socket.timeout:
                                pass
                        self.assertIsNotNone(challenge)
                        nonce, cookie = challenge[24:40], challenge[40:]
                        body = b'FH6MP-client-v2'+hello+nonce+cookie
                        proof = b'FH6PRF02'+hello[8:]+nonce+cookie+hmac.new(key, body, hashlib.sha256).digest()
                        client.sendto(proof, ('127.0.0.1', port))
                        accepted = client.recv(2048)
                        self.assertTrue(accepted.startswith(b'FH6ACC02'))
                        self.assertEqual(accepted[-32:], hmac.new(key, b'FH6MP-server-v2'+accepted[:-32], hashlib.sha256).digest())
                        slots.add(ACCEPT.unpack(accepted[:-32])[4])
                self.assertEqual(slots, {1, 2})
            finally:
                stop.set()
                worker.join(timeout=4)
                self.assertFalse(worker.is_alive())
        self.assertEqual(errors, [])

    def test_existing_directory_symlink_and_files_never_overwritten(self):
        self.destination.mkdir()
        marker = self.destination/'server.private.ini'
        marker.write_text('keep existing config')
        with self.assertRaises(FileExistsError):
            setup.create_instance(self.destination)
        self.assertEqual(marker.read_text(), 'keep existing config')
        alias = self.root/'alias'
        alias.symlink_to(self.destination, target_is_directory=True)
        with self.assertRaises(FileExistsError):
            setup.create_instance(alias)
        self.assertEqual(list(self.destination.iterdir()), [marker])

    def test_invalid_options_rejected_before_output(self):
        cases = [dict(port=True), dict(port=0), dict(port=65536), dict(address='0.0.0.0'),
                 dict(address='a\nkey=private'), dict(address='bad..name'), dict(address='a'*64),
                 dict(address='999.1.2.3'), dict(address='snowman.☃'), dict(bind='hostname'),
                 dict(name='private\nkey=value'), dict(name=' leading'), dict(name='a'*97),
                 dict(disable_ai=1), dict(spawn=(1., -1000., 2., 0.)),
                 dict(spawn=(1., 2., 3., float('nan')))]
        for options in cases:
            with self.subTest(options=options), self.assertRaises(setup.SetupError):
                setup.create_instance(self.destination, **options)
            self.assertFalse(self.destination.exists())

    def test_broken_rng_refused_without_emitting_credentials(self):
        with patch.object(setup.secrets, 'token_bytes', return_value=b'\0'*16):
            with self.assertRaises(setup.SetupError):
                setup.create_instance(self.destination)
        self.assertEqual([p.name for p in self.destination.iterdir()], ['.gitignore'])

    def test_cli_output_has_no_keys_and_reports_bounded_failures(self):
        command = [sys.executable, '-m', 'server.setup', str(self.destination)]
        completed = subprocess.run(command, capture_output=True, text=True, timeout=10)
        self.assertEqual(completed.returncode, 0, completed.stderr)
        summary = json.loads(completed.stdout)
        self.assertFalse(summary['server_started'])
        self.assertFalse(summary['credentials_printed'])
        for value in json.loads((self.destination/'server.secrets.json').read_text())['environment'].values():
            self.assertNotIn(value, completed.stdout+completed.stderr)
        repeated = subprocess.run(command, capture_output=True, text=True, timeout=10)
        self.assertEqual(repeated.returncode, 2)
        self.assertNotIn(str(self.destination), repeated.stderr)
        self.assertNotIn('Traceback', repeated.stderr)


if __name__ == '__main__':
    unittest.main()
