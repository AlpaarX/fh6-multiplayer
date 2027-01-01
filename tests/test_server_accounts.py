"""Provisioned account identity, presentation and real HTTP purchase boundaries."""
import hashlib
import http.client
import json
from pathlib import Path
import tempfile
import threading
import unittest
import subprocess
import sys
import os

from server.players import load_players, PlayersError
from server.services.accounts import AccountDirectory, account_capability, account_player_id, persistent_namespace
from server.services.economy import EconomyStore
from server.services.profiles import ProfileStore, ThreadingHTTPServer, handler
from tools.economy_client import EconomyClient


class ServerAccountTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.identity, self.key, self.room = bytes.fromhex('11'*16), bytes.fromhex('22'*32), '33'*16
        self.players = [{'identity': self.identity.hex(), 'key_env': 'PLAYER_KEY',
                         'enabled': True, 'display_name': 'Server Driver'}]
        self.env = {'PLAYER_KEY': self.key.hex()}
        self.players_file = self.root/'players.json'
        self.save_players()
        self.accounts = AccountDirectory(self.players_file, self.room, environ=self.env)
        self.token = account_capability(self.identity, self.key, bytes.fromhex(self.room))
        self.player = account_player_id(self.identity)
        self.room_id = hashlib.sha256(bytes.fromhex(self.room)).hexdigest()
        self.path = self.root/'fixture.sqlite3'
        self.economy = EconomyStore(self.path)
        self.server = ThreadingHTTPServer(('127.0.0.1', 0),
            handler(ProfileStore(self.path), self.room, accounts=self.accounts))
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def save_players(self):
        self.players_file.write_text(json.dumps({'schema': 1, 'players': self.players}))

    def test_persistent_namespace_initializers_publish_one_complete_private_id(self):
        from concurrent.futures import ThreadPoolExecutor
        directory=self.root/'new-server'
        with ThreadPoolExecutor(max_workers=8) as pool:
            values=list(pool.map(lambda _:persistent_namespace(directory),range(32)))
        self.assertEqual(len(set(values)),1)
        self.assertEqual((directory/'account-server-id').stat().st_mode&0o777,0o600)
        self.assertEqual(list(directory.glob('.account-id-*')),[])
        (directory/'account-server-id').write_text('corrupt')
        with self.assertRaises(ValueError):persistent_namespace(directory)

    def test_admin_uses_gameplay_persistent_namespace_and_provisioned_identity(self):
        root=Path(__file__).resolve().parents[1]
        config=self.root/'server.ini'
        config.write_text((root/'server/server.auth.example.ini').read_text().replace('players.example.json','players.json'))
        def admin(*args):
            return subprocess.run([sys.executable,str(root/'tools/economy_admin.py'),'--server-config',str(config),*args],
                                  env={**os.environ,**self.env},capture_output=True,text=True)
        result=admin('--identity','reward',self.identity.hex(),'--credits','250','--reward-id','aa'*16)
        self.assertEqual(result.returncode,0,result.stderr)
        directory=self.root/'data';namespace=persistent_namespace(directory)
        store=EconomyStore(directory/'profiles.sqlite3')
        self.assertEqual(store.load(namespace,self.player)['rewards'],['aa'*16])
        result=admin('--identity','show',self.identity.hex())
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertEqual(json.loads(result.stdout)['rewards'],['aa'*16])
        result=admin('--identity','reward','ff'*16,'--credits','1')
        self.assertNotEqual(result.returncode,0)

    def request(self, method='GET', path='/v1/account', body=None, token=None):
        c = http.client.HTTPConnection('127.0.0.1', self.server.server_port, timeout=3)
        c.request(method, path, json.dumps(body) if body is not None else None,
                  {'X-Room-Key': self.room, 'Authorization': 'Bearer '+(token or self.token)})
        response = c.getresponse();data = response.read();c.close()
        return response.status, json.loads(data) if data else None

    def test_projection_uses_server_name_and_ledger_not_client_save(self):
        code, value = self.request()
        self.assertEqual(code, 200)
        self.assertEqual((value['account'], value['display_name']), (self.player, 'Server Driver'))
        self.assertEqual((value['credits'], value['xp'], value['level'], value['cars']), (0, 0, 1, []))
        self.economy.issue_reward(self.room_id, self.player, '44'*16, 500, 2500)
        self.request('POST', '/v1/economy/claim', {'request':'55'*16, 'revision':0, 'reward':'44'*16})
        value = self.request()[1]
        self.assertEqual((value['credits'], value['xp'], value['level']), (500, 2500, 3))
        self.assertEqual(self.request(path='/v1/profile')[0], 409)

    def test_unprovisioned_token_cannot_create_or_read_an_account(self):
        self.assertEqual(self.request(token='66'*32)[0], 403)
        self.assertEqual(self.request(token=self.key.hex())[0], 403)
        other_room = account_capability(self.identity, self.key, bytes.fromhex('77'*16))
        self.assertEqual(self.request(token=other_room)[0], 403)
        with self.economy.connect() as db:
            self.assertEqual(db.execute('SELECT count(*) FROM economy_accounts').fetchone()[0], 0)

    def test_disable_and_key_rotation_revoke_access_but_keep_account(self):
        self.request()
        self.players[0]['enabled'] = False;self.save_players()
        self.assertEqual(self.request()[0], 403)
        self.players[0]['enabled'] = True;self.save_players()
        self.env['PLAYER_KEY'] = '88'*32
        self.assertEqual(self.request()[0], 403)
        token = account_capability(self.identity, bytes.fromhex(self.env['PLAYER_KEY']), bytes.fromhex(self.room))
        self.assertEqual(self.request(token=token)[1]['account'], self.player)

    def test_bad_directory_fails_closed(self):
        self.players_file.write_text('{')
        self.assertEqual(self.request()[0], 503)

    def test_server_price_receipt_and_forged_balance_boundaries(self):
        self.economy.issue_reward(self.room_id, self.player, '44'*16, 500)
        self.request('POST', '/v1/economy/claim', {'request':'55'*16, 'revision':0, 'reward':'44'*16})
        self.economy.set_catalog(self.room_id, 1215, 300)
        body = {'request':'99'*16, 'revision':1, 'model':1215, 'catalog_version':1}
        self.assertEqual(self.request('POST', '/v1/economy/buy', {**body, 'price':1})[0], 400)
        self.assertEqual(self.request('PUT', '/v1/account', {'credits':999999})[0], 403)
        receipt = self.request('POST', '/v1/economy/buy', body)
        self.assertEqual(receipt[0], 200)
        self.assertEqual(self.request('POST', '/v1/economy/buy', body), receipt)
        state = self.request()[1]
        self.assertEqual((state['credits'], len(state['cars'])), (200, 1))
        self.assertEqual(self.request('POST', '/v1/economy/buy', {**body,'request':'aa'*16,'revision':2})[0], 409)

    def test_display_names_reject_markup_control_and_bidi(self):
        for name in ['[HIGHLIGHT:Admin]', '<Admin>', 'a\nb', '\u202eAdmin', ' '+ 'Driver', 'a'*49]:
            self.players[0]['display_name'] = name;self.save_players()
            with self.assertRaises(PlayersError):load_players(self.players_file, self.env)
        self.players[0]['display_name'] = 'レーサー 7';self.save_players()
        self.assertEqual(self.request()[1]['display_name'], 'レーサー 7')

    def test_existing_unnamed_players_get_server_generated_name(self):
        del self.players[0]['display_name'];self.save_players()
        self.assertEqual(self.request()[1]['display_name'], 'Player 11111111')

    def test_real_client_uses_provisioned_credentials_without_exposing_psk(self):
        config = self.root/'player.private.ini'
        config.write_text('[authentication]\nidentity='+self.identity.hex()+'\nkey='+self.key.hex()+'\n')
        client = EconomyClient(config, self.root/'pending.json', room=self.room,
                    endpoint=f'http://127.0.0.1:{self.server.server_port}/v1/profile')
        self.assertEqual(client.request('GET', account=True)['account'], self.player)
        self.assertNotIn(self.key.hex(), client.headers['Authorization'])
        previous = client.identity
        config.write_text('[authentication]\nidentity='+self.identity.hex()+'\nkey='+'88'*32+'\n')
        self.env['PLAYER_KEY'] = '88'*32
        rotated = EconomyClient(config, self.root/'pending.json', room=self.room,
                    endpoint=f'http://127.0.0.1:{self.server.server_port}/v1/profile')
        self.assertEqual(rotated.identity, previous)  # Pending receipts survive key rotation.
        self.assertEqual(rotated.request('GET', account=True)['account'], self.player)


if __name__ == '__main__':
    unittest.main()
