import concurrent.futures
import hashlib
import http.client
import json
from pathlib import Path
import sqlite3
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from urllib.error import URLError, HTTPError

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from economy_store import EconomyStore, EconomyError, MAX_CREDITS, MAX_XP
from profile_server import ProfileStore, ThreadingHTTPServer, handler, EMPTY
from economy_client import EconomyClient


class EconomyTests(unittest.TestCase):
    room = 'a' * 64
    player = 'b' * 64
    other = 'c' * 64

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / 'economy.sqlite3'
        self.store = EconomyStore(self.path)

    def claim(self, request='1' * 32, revision=0, reward='a' * 32, player=None):
        return self.store.transact(self.room, player or self.player, 'claim',
                                   {'request': request, 'revision': revision, 'reward': reward})

    def fund(self, credits=100, xp=50, model=None):
        self.store.issue_reward(self.room, self.player, 'a' * 32, credits, xp, model)
        return self.claim()

    def buy(self, request='2' * 32, revision=1, version=1, model=1215):
        return self.store.transact(self.room, self.player, 'buy',
            {'request': request, 'revision': revision, 'model': model, 'catalog_version': version})

    def assert_error(self, code, function, *args, **kwargs):
        with self.assertRaises(EconomyError) as caught:
            function(*args, **kwargs)
        self.assertEqual(caught.exception.code, code)

    def test_fresh_ledger_is_separate_from_opaque_saves_rooms_and_players(self):
        snapshots = ProfileStore(self.path)
        snapshots.load(self.room, self.player)
        data = b'credits=999999999 xp=999999999 garage=all'
        name = b'User/profile'
        raw = b'FH6SAVE1' + struct.pack('<IHI', 1, len(name), len(data)) + name + data
        self.assertEqual(snapshots.save(self.room, self.player, 0, raw), 1)
        state = self.store.load(self.room, self.player)
        self.assertEqual(state, {'revision': 0, 'credits': 0, 'xp': 0, 'cars': [], 'rewards': []})
        self.fund(model=1215)
        self.assertEqual(EconomyStore(self.path).load(self.room, self.player)['credits'], 100)
        self.assertEqual(self.store.load(self.room, self.other)['credits'], 0)
        self.assertEqual(self.store.load('d' * 64, self.player)['cars'], [])

    def test_reward_claim_is_host_issued_player_bound_and_one_time(self):
        self.store.issue_reward(self.room, self.player, 'a' * 32, 100, 50, 1215)
        self.assert_error(403, self.claim, player=self.other)
        first = self.claim()
        self.assertEqual(first['credits'], 100)
        self.assertEqual(first['xp'], 50)
        self.assertEqual([car['model'] for car in first['cars']], [1215])
        self.assertEqual(self.claim(), first)  # Lost response retry, same receipt.
        self.assert_error(409, self.claim, request='2' * 32, revision=1)
        self.assert_error(403, self.claim, request='2' * 32, revision=1, reward='f' * 32)
        self.assertEqual(self.store.load(self.room, self.player)['rewards'], [])

    def test_host_reward_issue_retry_and_identifier_conflict(self):
        self.fund()
        self.store.issue_reward(self.room, self.player, 'a' * 32, 100, 50)
        self.assert_error(409, self.store.issue_reward, self.room, self.player, 'a' * 32, 200)
        self.assertEqual(self.store.load(self.room, self.player)['credits'], 100)

    def test_server_price_ownership_and_repeated_same_model_instances(self):
        self.fund()
        self.store.set_catalog(self.room, 1215, 40)
        first = self.buy()
        self.assertEqual(first['credits'], 60)
        self.assertEqual(self.buy(), first)
        second = self.buy(request='3' * 32, revision=2)
        self.assertEqual(second['credits'], 20)
        self.assertEqual(len(second['cars']), 2)
        self.assertNotEqual(second['cars'][0]['id'], second['cars'][1]['id'])
        self.assert_error(409, self.buy, request='4' * 32, revision=3)

    def test_catalog_price_change_disable_and_unknown_car_are_refused(self):
        self.fund()
        self.assert_error(403, self.buy)
        self.store.set_catalog(self.room, 1215, 40)
        self.store.set_catalog(self.room, 1215, 90)
        self.assert_error(409, self.buy)
        self.assertEqual(self.buy(version=2)['credits'], 10)
        self.store.set_catalog(self.room, 1215, 1, enabled=False)
        self.assert_error(403, self.buy, request='3' * 32, revision=2, version=3)

    def test_simultaneous_retries_mint_and_spend_once(self):
        self.store.issue_reward(self.room, self.player, 'a' * 32, 100, 50)
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
            receipts = list(pool.map(lambda _: self.claim(), range(16)))
        self.assertTrue(all(receipt == receipts[0] for receipt in receipts))
        self.store.set_catalog(self.room, 1215, 60)
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
            receipts = list(pool.map(lambda _: self.buy(), range(16)))
        self.assertTrue(all(receipt == receipts[0] for receipt in receipts))
        self.assertEqual(self.store.load(self.room, self.player)['credits'], 40)
        with self.store.connect() as db:
            self.assertEqual(db.execute('SELECT COUNT(*) FROM economy_ledger').fetchone()[0], 2)

    def test_concurrent_different_purchases_cannot_double_spend(self):
        self.fund()
        self.store.set_catalog(self.room, 1215, 60)
        def attempt(index):
            try:
                self.buy(request=f'{index:032x}')
                return 200
            except EconomyError as error:
                return error.code
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
            codes = list(pool.map(attempt, range(2, 10)))
        self.assertEqual(codes.count(200), 1)
        state = self.store.load(self.room, self.player)
        self.assertEqual(state['credits'], 40)
        self.assertEqual(len(state['cars']), 1)

    def test_failed_write_rolls_back_reward_balance_car_and_receipt(self):
        self.store.issue_reward(self.room, self.player, 'a' * 32, 100, 50, 1215)
        with self.store.connect() as db:
            db.execute("CREATE TRIGGER fail_ledger BEFORE INSERT ON economy_ledger BEGIN SELECT RAISE(ABORT,'fixture'); END")
        with self.assertRaises(sqlite3.IntegrityError):
            self.claim()
        self.assertEqual(self.store.load(self.room, self.player),
                         {'revision': 0, 'credits': 0, 'xp': 0, 'cars': [], 'rewards': ['a' * 32]})
        with self.store.connect() as db:
            db.execute('DROP TRIGGER fail_ledger')
        self.assertEqual(self.claim()['credits'], 100)

    def test_caps_reject_and_roll_back_without_consuming_reward(self):
        self.fund(credits=MAX_CREDITS, xp=MAX_XP)
        self.store.issue_reward(self.room, self.player, 'b' * 32, 1, 1)
        self.assert_error(409, self.claim, request='2' * 32, revision=1, reward='b' * 32)
        state = self.store.load(self.room, self.player)
        self.assertEqual(state['credits'], MAX_CREDITS)
        self.assertEqual(state['rewards'], ['b' * 32])

    def test_reused_receipt_different_content_or_operation_is_refused(self):
        self.fund()
        self.store.set_catalog(self.room, 1215, 1)
        self.assert_error(409, self.buy, request='1' * 32)
        self.assert_error(409, self.claim, revision=1)
        self.assertEqual(self.store.load(self.room, self.player)['credits'], 100)

    def test_player_fields_never_mint_or_override_server_values(self):
        good = {'request': '2' * 32, 'revision': 0, 'model': 1215, 'catalog_version': 1}
        for field in ('credits', 'money', 'xp', 'price', 'cars', 'host', 'player'):
            self.assert_error(400, self.store.transact, self.room, self.player, 'buy', {**good, field: 999})
        for operation in ('set', 'reward', 'grant', 'admin', 'set-money'):
            self.assert_error(403, self.store.transact, self.room, self.player, operation, good)
        for value in (True, -1, 1.0, '1', None, 2**64):
            self.assert_error(400, self.store.transact, self.room, self.player, 'buy', {**good, 'revision': value})
        self.assertEqual(self.store.load(self.room, self.player)['credits'], 0)


class EconomyHTTPTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / 'profiles.sqlite3'
        self.profiles = ProfileStore(self.path)
        self.room_key, self.token = '1' * 32, '2' * 64
        self.room = hashlib.sha256(bytes.fromhex(self.room_key)).hexdigest()
        self.player = hashlib.sha256(bytes.fromhex(self.token)).hexdigest()
        self.store = EconomyStore(self.path)
        self.server = ThreadingHTTPServer(('127.0.0.1', 0), handler(self.profiles, self.room_key, authoritative_economy=True))
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def request(self, method, path='/v1/economy', body=None, headers=None):
        auth = {'Authorization': 'Bearer ' + self.token, 'X-Room-Key': self.room_key}
        if headers is not None:
            auth = headers
        if type(body) is dict:
            body = json.dumps(body).encode()
        connection = http.client.HTTPConnection('127.0.0.1', self.server.server_port, timeout=3)
        connection.request(method, path, body=body, headers=auth)
        response = connection.getresponse()
        data = response.read()
        result = response.status, json.loads(data) if data else None
        connection.close()
        return result

    def test_authenticated_player_only_reads_own_economy_and_claims_host_reward(self):
        self.assertEqual(self.request('GET', headers={})[0], 403)
        self.assertEqual(self.request('GET')[1]['credits'], 0)
        self.store.issue_reward(self.room, self.player, 'a' * 32, 100, 50, 1215)
        body = {'request': '1' * 32, 'revision': 0, 'reward': 'a' * 32}
        code, receipt = self.request('POST', '/v1/economy/claim', body)
        self.assertEqual((code, receipt['credits'], receipt['xp']), (200, 100, 50))
        self.assertEqual(self.request('POST', '/v1/economy/claim', body)[1], receipt)
        auth = {'Authorization': 'Bearer ' + '3' * 64, 'X-Room-Key': self.room_key}
        self.assertEqual(self.request('GET', headers=auth)[1]['credits'], 0)
        self.assertEqual(self.request('POST', '/v1/economy/claim', body, headers=auth)[0], 403)

    def test_guest_admin_and_opaque_snapshot_bypass_are_denied_without_mutation(self):
        self.store.issue_reward(self.room, self.player, 'a' * 32, 100)
        before = self.store.load(self.room, self.player)
        for path in ('/v1/economy', '/v1/economy/money', '/v1/economy/xp', '/v1/economy/cars',
                     '/v1/economy/reward', '/v1/admin', '/v1/admin/time', '/v1/admin/weather', '/v1/profile'):
            self.assertEqual(self.request('POST', path, {'credits': 999999})[0], 403)
            self.assertEqual(self.request('PUT', path, {'credits': 999999})[0], 403)
        self.assertEqual(self.request('PUT', '/v1/profile', EMPTY)[0], 403)
        self.assertEqual(self.request('GET', '/v1/profile')[0], 409)
        self.assertEqual(self.store.load(self.room, self.player), before)
        with self.profiles.connect() as db:
            self.assertEqual(db.execute('SELECT COUNT(*) FROM profiles').fetchone()[0], 0)

    def test_real_http_catalog_buy_and_body_validation(self):
        self.store.issue_reward(self.room, self.player, 'a' * 32, 100)
        self.request('POST', '/v1/economy/claim', {'request': '1' * 32, 'revision': 0, 'reward': 'a' * 32})
        self.store.set_catalog(self.room, 1215, 40)
        self.assertEqual(self.request('GET', '/v1/economy/catalog')[1], [{'model': 1215, 'price': 40, 'version': 1}])
        body = {'request': '2' * 32, 'revision': 1, 'model': 1215, 'catalog_version': 1}
        self.assertEqual(self.request('POST', '/v1/economy/buy', {**body, 'price': 0})[0], 400)
        for bad in (b'{}', b'[]', b'not json', b'{"request":"x","request":"y"}', b'[' * 2000 + b']' * 2000):
            self.assertEqual(self.request('POST', '/v1/economy/buy', bad)[0], 400)
        code, state = self.request('POST', '/v1/economy/buy', body)
        self.assertEqual((code, state['credits'], len(state['cars'])), (200, 60, 1))

    def client(self, token=None):
        config = Path(self.temp.name) / ('profile-' + (token or self.token)[:4] + '.ini')
        config.write_text('[profile]\nendpoint=http://127.0.0.1:' + str(self.server.server_port) + '/v1/profile\n' +
                          'room=' + self.room_key + '\ntoken=' + (token or self.token) + '\n', encoding='utf-16')
        return EconomyClient(config, Path(self.temp.name) / 'pending.json')

    def test_player_client_recovers_lost_committed_response_without_double_reward(self):
        self.store.issue_reward(self.room, self.player, 'a' * 32, 100, 50, 1215)
        client = self.client()
        request = client.request
        def lost_response(method, route='', body=None):
            result = request(method, route, body)
            if method == 'POST':
                raise URLError('fixture: response lost after server committed')
            return result
        client.request = lost_response
        with self.assertRaises(URLError):
            client.transact('claim', reward='a' * 32)
        self.assertTrue(client.pending.exists())
        self.assertNotIn(self.token, client.pending.read_text())
        with self.assertRaises(ValueError):
            client.transact('claim', reward='a' * 32)
        with self.assertRaises(ValueError):
            self.client(token='3' * 64).retry()
        client.request = request
        result = client.retry()
        self.assertEqual((result['credits'], result['xp'], len(result['cars'])), (100, 50, 1))
        self.assertFalse(client.pending.exists())
        self.assertEqual(self.store.load(self.room, self.player)['revision'], 1)

    def test_player_client_definitive_rejection_clears_pending_request(self):
        client = self.client()
        with self.assertRaises(HTTPError) as caught:
            client.transact('claim', reward='a' * 32)
        self.assertEqual(caught.exception.code, 403)
        self.assertFalse(client.pending.exists())

    def test_non_ascii_room_key_is_rejected(self):
        headers = {'Authorization': 'Bearer ' + self.token, 'X-Room-Key': 'é' * 32}
        self.assertEqual(self.request('GET', headers=headers)[0], 403)

    def test_local_host_cli_reward_is_claimable_through_player_client(self):
        config = Path(self.temp.name) / 'room.json'
        config.write_text(json.dumps({'room': self.room_key}))
        script = Path(__file__).resolve().parents[1] / 'tools/economy_admin.py'
        result = subprocess.run([sys.executable, str(script), '--config', str(config), '--db', str(self.path),
                                 'reward', self.player, '--credits', '25000', '--xp', '100', '--model', '1215',
                                 '--reward-id', 'a' * 32], capture_output=True, text=True, check=True)
        self.assertEqual(json.loads(result.stdout), {'reward': 'a' * 32})
        state = self.client().transact('claim', reward='a' * 32)
        self.assertEqual((state['credits'], state['xp'], state['cars'][0]['model']), (25000, 100, 1215))


if __name__ == '__main__':
    unittest.main()
