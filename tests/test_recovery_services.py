"""Exercise real HTTP services after migration/restore of synthetic storage only."""
from contextlib import closing, contextmanager
import hashlib
import http.client
import json
from pathlib import Path
import sqlite3
import struct
import tempfile
import threading
import unittest

from release.upgrade_rehearsal import logical_state, rehearse
from server.services.economy import EconomyStore
from server.services.profiles import ProfileStore, ThreadingHTTPServer, handler


ROOM = '17' * 16
TOKEN = '29' * 32
ROOM_ID = hashlib.sha256(bytes.fromhex(ROOM)).hexdigest()
PLAYER = hashlib.sha256(bytes.fromhex(TOKEN)).hexdigest()
FUND_REWARD = '31' * 16
PENDING_REWARD = '42' * 16
FUND = dict(request='53' * 16, revision=0, reward=FUND_REWARD)
BUY = dict(request='64' * 16, revision=1, model=232, catalog_version=1)
LATER_CLAIM = dict(request='75' * 16, revision=2, reward=PENDING_REWARD)


def snapshot(value):
    name = b'User/recovery-fixture'
    return b'FH6SAVE1'+struct.pack('<IHI', 1, len(name), len(value))+name+value


class RecoveryServicesTests(unittest.TestCase):
    @contextmanager
    def service(self, path, *, authoritative=False):
        # The caller supplies only this test's temporary database paths. Never
        # read optional-service defaults, room files, environment or real saves.
        server = ThreadingHTTPServer(('127.0.0.1', 0), handler(
            ProfileStore(path), ROOM, authoritative_economy=authoritative))
        thread = threading.Thread(target=server.serve_forever,
                                  kwargs={'poll_interval': .02})
        thread.start()

        def request(method, route, body=None, *, revision=None, authorized=True):
            headers = {'X-Room-Key': ROOM, 'Authorization': 'Bearer '+TOKEN} if authorized else {}
            if revision is not None:
                headers['If-Match'] = str(revision)
            if isinstance(body, dict):
                body = json.dumps(body).encode()
                headers['Content-Type'] = 'application/json'
            with closing(http.client.HTTPConnection('127.0.0.1', server.server_port, timeout=3)) as connection:
                connection.request(method, route, body=body, headers=headers)
                response = connection.getresponse()
                data = response.read()
                if response.getheader('Content-Type') == 'application/json':
                    data = json.loads(data)
                return response.status, response.getheader('ETag'), data

        try:
            yield request
        finally:
            server.shutdown()
            server.server_close()
            thread.join(timeout=3)
            self.assertFalse(thread.is_alive(), 'owned recovery service did not stop')

    def test_candidate_and_rollback_preserve_http_revisions_and_economy_receipts(self):
        for legacy in (False, True):
            with self.subTest(legacy=legacy), tempfile.TemporaryDirectory(prefix='fh6-recovery-services-') as temporary:
                root = Path(temporary)
                source = root/'synthetic-source.sqlite3'
                before = snapshot(b'synthetic pre-backup progress')
                later = snapshot(b'synthetic candidate-only progress')
                ledger = EconomyStore(source)
                ledger.set_catalog(ROOM_ID, 232, 250)
                ledger.issue_reward(ROOM_ID, PLAYER, FUND_REWARD, credits=1000, xp=50)
                ledger.issue_reward(ROOM_ID, PLAYER, PENDING_REWARD, credits=50, xp=10)
                with self.service(source) as request:
                    self.assertEqual(request('GET', '/v1/profile')[:2], (200, '0'))
                    self.assertEqual(request('PUT', '/v1/profile', before, revision=0), (200, '1', b''))
                    funded = request('POST', '/v1/economy/claim', FUND)
                    bought = request('POST', '/v1/economy/buy', BUY)
                    baseline_economy = request('GET', '/v1/economy')
                    self.assertEqual((funded[0], bought[0]), (200, 200))
                    self.assertEqual((baseline_economy[2]['revision'], baseline_economy[2]['credits'],
                                      baseline_economy[2]['xp'], len(baseline_economy[2]['cars'])), (2, 750, 50, 1))
                    self.assertEqual(baseline_economy[2]['rewards'], [PENDING_REWARD])
                if legacy:
                    # Exact previously shipped schema, before version metadata;
                    # this modifies only the fresh synthetic fixture above.
                    with closing(sqlite3.connect(source)) as db, db:
                        db.execute('DROP TABLE fh6_schema_versions')
                baseline = logical_state(source)
                output = root/'rehearsal'
                result = rehearse(source, output, ['profiles', 'economy'])
                self.assertEqual((result['migration'], result['rollback']), ('pass', 'pass'))
                backup = logical_state(output/'backup.sqlite3')
                self.assertEqual(backup, baseline)

                # Boot current canonical application against both independent
                # outputs. Replayed historical receipts return their original
                # responses without minting/spending again after recovery.
                for filename in ('candidate.sqlite3', 'rollback.sqlite3'):
                    with self.service(output/filename) as request:
                        self.assertEqual(request('GET', '/v1/profile', authorized=False)[0], 403)
                        self.assertEqual(request('GET', '/v1/profile'), (200, '1', before))
                        self.assertEqual(request('PUT', '/v1/profile', later, revision=0)[0], 409)
                        self.assertEqual(request('GET', '/v1/profile'), (200, '1', before))
                        self.assertEqual(request('GET', '/v1/economy'), baseline_economy)
                        self.assertEqual(request('POST', '/v1/economy/claim', FUND), funded)
                        self.assertEqual(request('POST', '/v1/economy/buy', BUY), bought)
                        self.assertEqual(request('POST', '/v1/economy/buy', {**BUY, 'model': 233})[0], 409)
                        self.assertEqual(request('GET', '/v1/economy'), baseline_economy)

                # Candidate writes after the backup survive its own restart.
                # Returning to the backup correctly excludes those later writes.
                with self.service(output/'candidate.sqlite3') as request:
                    self.assertEqual(request('PUT', '/v1/profile', later, revision=1), (200, '2', b''))
                    claimed = request('POST', '/v1/economy/claim', LATER_CLAIM)
                    self.assertEqual((claimed[0], claimed[2]['revision'], claimed[2]['credits']), (200, 3, 800))
                with self.service(output/'candidate.sqlite3') as request:
                    self.assertEqual(request('GET', '/v1/profile'), (200, '2', later))
                    self.assertEqual(request('POST', '/v1/economy/claim', LATER_CLAIM), claimed)
                    self.assertEqual(request('GET', '/v1/economy')[2]['revision'], 3)
                with self.service(output/'rollback.sqlite3') as request:
                    self.assertEqual(request('GET', '/v1/profile'), (200, '1', before))
                    self.assertEqual(request('GET', '/v1/economy'), baseline_economy)
                with self.service(output/'rollback.sqlite3', authoritative=True) as request:
                    self.assertEqual(request('GET', '/v1/profile')[0], 409)
                    self.assertEqual(request('PUT', '/v1/profile', later, revision=1)[0], 403)
                    self.assertEqual(request('PUT', '/v1/economy', {'credits': 999999})[0], 403)
                    self.assertEqual(request('POST', '/v1/economy/buy', BUY), bought)
                    self.assertEqual(request('GET', '/v1/economy'), baseline_economy)
                self.assertEqual(logical_state(source), baseline)
                self.assertEqual(logical_state(output/'backup.sqlite3'), backup)


if __name__ == '__main__':
    unittest.main()
