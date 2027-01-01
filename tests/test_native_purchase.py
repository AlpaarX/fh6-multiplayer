"""Native purchase wire through real authentication and the durable economy ledger."""
import hashlib
import sqlite3
import struct
import unittest
from unittest.mock import patch

from tests import test_authenticated_server as auth_tests
from server.auth import AuthRelay, CAPABILITIES, CAPABILITIES_REPLY, CAP_SUPPORTED
from server.config import load_config
from server.protocol import purchase_protocol as wire
from server.services.accounts import account_player_id


class NativePurchaseTests(unittest.TestCase):
    def setUp(self):
        auth_tests.AuthTests.setUp(self)
        # These replay/version scenarios administer one exact catalogue row.
        self.config_path.write_text(self.config_path.read_text().replace('catalogue=autoshow', 'catalogue=manual'))
        self.config = load_config(self.config_path)
        self.relay = AuthRelay(self.config)
    save_players = auth_tests.AuthTests.save_players
    hello = auth_tests.AuthTests.hello
    proof = auth_tests.AuthTests.proof
    handshake = auth_tests.AuthTests.handshake
    send = auth_tests.AuthTests.send
    decode_replies = auth_tests.AuthTests.decode_replies

    def exchange(self, client, raw, now=1):
        replies = self.decode_replies(client, self.send(client, raw, now))
        self.assertEqual(len(replies), 1)
        return replies[0]

    def negotiate(self, client, mask=CAP_SUPPORTED, now=1):
        raw = CAPABILITIES.pack(b'FH6CAP02', b'c'*16, 1, mask, 3)
        fields = CAPABILITIES_REPLY.unpack(self.exchange(client, raw, now))
        self.assertEqual(fields[-2:], (mask, 0))

    def funded(self):
        self.relay.open_accounts()
        store, namespace = self.relay.account_store, self.relay.account_namespace
        player = account_player_id(self.identities[0])
        store.set_catalog(namespace, 4147, 25000)
        store.issue_reward(namespace, player, 'aa'*16, credits=100000)
        store.transact(namespace, player, 'claim',
                       {'request': 'bb'*16, 'revision': 0, 'reward': 'aa'*16})
        client = self.handshake()
        self.negotiate(client)
        return client

    def state(self, index=0):
        return self.relay.account_store.load(self.relay.account_namespace,
                                            account_player_id(self.identities[index]))

    def quote(self, client, model=4147, now=2):
        return wire.QUOTE_REPLY.unpack(self.exchange(client,
            wire.QUOTE_REQUEST.pack(b'FH6PCQ01', b'q'*16, model), now))

    def intent(self, request=b'r'*16, revision=1, version=1, model=4147):
        return wire.BUY_REQUEST.pack(b'FH6PBQ01', request, revision, version, model)

    def buy(self, client, raw=None, now=3):
        return wire.BUY_REPLY.unpack(self.exchange(client, raw or self.intent(), now))

    def painted_intent(self, request=b'p'*16, revision=1, index=3):
        return wire.BUY_PAINT_REQUEST.pack(b'FH6PBQ02', request, revision, 1, 4147, 1, index)

    def test_black_factory_purchase_replays_exact_receipt_after_legacy_buy(self):
        client = self.funded()
        intent = self.painted_intent()
        first = self.buy(client, intent)
        self.assertEqual(first[3:5], (0, 4147))
        self.assertEqual(first[6:], (2, 75000))
        car = self.state()['cars'][0]
        self.assertEqual((car['id'], car['paint_kind'], car['paint_index']),
                         (first[5].hex(), 1, 3))
        legacy = self.buy(client, self.intent(b'l'*16, revision=2), now=4)
        self.assertEqual(legacy[3], 0)
        self.assertNotEqual(legacy[5], first[5])
        before = self.state()
        self.assertEqual(self.buy(client, intent, now=5), first)
        self.assertEqual(self.state(), before)
        self.assertEqual((before['revision'], before['credits'], len(before['cars'])),
                         (3, 50000, 2))
        changed = self.painted_intent(index=2)
        self.assertEqual(self.buy(client, changed, now=6)[3], 409)
        self.assertEqual(self.state(), before)

    def test_black_commit_response_loss_and_restart_preserve_one_painted_instance(self):
        client = self.funded()
        intent = self.painted_intent()
        transact = self.relay.account_store.transact
        def committed_then_lost(*args, **kwargs):
            transact(*args, **kwargs)
            raise sqlite3.OperationalError('paint receipt lost after durable commit')
        with patch.object(self.relay.account_store, 'transact', side_effect=committed_then_lost):
            self.assertEqual(self.buy(client, intent)[3], 503)
        committed = self.state()
        self.assertEqual((committed['revision'], committed['credits'], len(committed['cars'])),
                         (2, 75000, 1))
        self.relay = AuthRelay(load_config(self.config_path))
        client = self.handshake(now=3.1)
        self.negotiate(client, now=3.2)
        receipt = self.buy(client, intent, now=4)
        self.assertEqual(receipt[3], 0)
        self.assertEqual(receipt[6:], (2, 75000))
        self.assertEqual(self.state(), committed)
        self.assertEqual(self.buy(client, intent, now=5), receipt)

    def test_quote_is_read_only_bound_and_commit_has_authoritative_receipt(self):
        client = self.funded()
        before = self.state()
        quote = self.quote(client)
        expected_server = hashlib.sha256(b'FH6/purchase-server/v1\0' +
            self.relay.account_namespace.encode('ascii')).digest()
        self.assertEqual(quote, (b'FH6PCV01', client['sid'], b'q'*16, 0,
                                4147, 25000, 1, 1, expected_server))
        self.assertEqual(self.state(), before)
        receipt = self.buy(client)
        self.assertEqual(receipt[:5], (b'FH6PBV01', client['sid'], b'r'*16, 0, 4147))
        self.assertEqual(receipt[6:], (2, 75000))
        state = self.state()
        self.assertEqual((state['revision'], state['credits']), (2, 75000))
        self.assertEqual([(car['id'], car['model']) for car in state['cars']],
                         [(receipt[5].hex(), 4147)])

    def test_lost_response_exact_retry_replays_original_after_later_purchase(self):
        client = self.funded()
        first = self.buy(client)  # Treat this response as lost by the consumer.
        self.buy(client, self.intent(b's'*16, revision=2), now=4)
        before = self.state()
        replay = self.buy(client, now=5)
        self.assertEqual(replay, first)
        self.assertEqual(self.state(), before)
        self.assertEqual((before['revision'], before['credits'], len(before['cars'])),
                         (3, 50000, 2))

    def test_post_commit_storage_uncertainty_retries_same_request_once(self):
        client = self.funded()
        original = self.relay.account_store.transact
        def committed_then_lost(*args, **kwargs):
            original(*args, **kwargs)
            raise sqlite3.OperationalError('reply unavailable after durable commit')
        with patch.object(self.relay.account_store, 'transact', side_effect=committed_then_lost):
            uncertain = self.buy(client)
        self.assertEqual(uncertain[3:], (503, 4147, bytes(16), 0, 0))
        committed = self.state()
        receipt = self.buy(client, now=4)
        self.assertEqual(receipt[3], 0)
        self.assertEqual(receipt[6:], (2, 75000))
        self.assertEqual(self.state(), committed)
        self.assertEqual(len(committed['cars']), 1)

    def test_restart_rotates_transport_but_retains_namespace_player_and_receipt(self):
        client = self.funded()
        namespace = self.quote(client)[-1]
        first = self.buy(client)
        previous_room, previous_session = client['room'], client['sid']
        self.relay = AuthRelay(load_config(self.config_path))
        client = self.handshake()
        self.negotiate(client)
        self.assertNotEqual(client['room'], previous_room)
        self.assertNotEqual(client['sid'], previous_session)
        self.assertEqual(self.quote(client)[-1], namespace)
        replay = self.buy(client)
        self.assertEqual(replay[1], client['sid'])
        self.assertEqual(replay[2:], first[2:])
        self.assertEqual((self.state()['credits'], len(self.state()['cars'])), (75000, 1))

    def test_missing_purchase_capability_cannot_open_ledger(self):
        client = self.handshake()
        quote = wire.QUOTE_REQUEST.pack(b'FH6PCQ01', b'q'*16, 4147)
        for mask in (None, 3):
            if mask is not None:
                self.negotiate(client, mask)
            self.assertFalse(self.send(client, quote, 2))
            self.assertFalse(self.send(client, self.intent(), 3))
            self.assertIsNone(self.relay.account_store)

    def test_malformed_price_account_and_extra_fields_never_reach_store(self):
        client = self.handshake()
        self.negotiate(client)
        quote = wire.QUOTE_REQUEST.pack(b'FH6PCQ01', b'q'*16, 4147)
        buy = self.intent()
        malformed = [quote[:-1], quote+b'!', quote+self.identities[1],
            wire.QUOTE_REQUEST.pack(b'FH6PCQ01', bytes(16), 4147),
            buy[:-1], buy+struct.pack('<I', 1), buy+self.identities[1],
            self.intent(bytes(16)), self.intent(version=0), self.intent(model=0),
            self.intent(revision=2**63-1)]
        for raw in malformed:
            with self.subTest(raw=raw):
                self.assertFalse(self.send(client, raw, 2))
        self.assertFalse(self.relay.receive(buy, client['address'], 3))
        self.assertIsNone(self.relay.account_store)

    def test_stale_price_revision_insufficient_funds_and_reused_id_do_not_spend(self):
        client = self.funded()
        before = self.state()
        self.relay.account_store.set_catalog(self.relay.account_namespace, 4147, 30000)
        self.assertEqual(self.buy(client)[3], 409)  # Prior catalogue version.
        self.assertEqual(self.state(), before)
        self.assertEqual(self.buy(client, self.intent(revision=0, version=2), 4)[3], 409)
        self.relay.account_store.set_catalog(self.relay.account_namespace, 4147, 100001)
        self.assertEqual(self.buy(client, self.intent(version=3), 5)[3], 409)
        self.assertEqual(self.state(), before)
        self.relay.account_store.set_catalog(self.relay.account_namespace, 4147, 25000)
        self.assertEqual(self.buy(client, self.intent(version=4), 6)[3], 0)
        committed = self.state()
        self.assertEqual(self.buy(client, self.intent(version=4, revision=2), 7)[3], 409)
        self.assertEqual(self.state(), committed)

    def test_forbidden_quote_still_supplies_scope_for_pending_recovery(self):
        client = self.funded()
        good = self.quote(client)
        denied = self.quote(client, model=1, now=3)
        self.assertEqual(denied[3:8], (403, 1, 0, 0, 0))
        self.assertEqual(denied[-1], good[-1])
        before = self.state()
        self.assertEqual(self.buy(client, self.intent(model=1), 4)[3], 403)
        self.assertEqual(self.state(), before)

    def test_buy_identity_is_session_bound_not_request_supplied(self):
        owner = self.funded()
        owned = self.buy(owner)
        other = self.handshake(1, now=3.1)
        self.negotiate(other, now=3.2)
        denied = self.buy(other, self.intent(revision=0), 3.3)
        self.assertEqual(denied[3], 409)
        self.assertEqual((self.state(1)['credits'], self.state(1)['cars']), (0, []))
        self.assertEqual(self.buy(owner, now=3.4), owned)

    def test_wire_encoder_bounds_and_storage_unavailable_scope(self):
        self.assertEqual((wire.QUOTE_REQUEST.size, wire.QUOTE_REPLY.size,
                          wire.BUY_REQUEST.size, wire.BUY_REPLY.size), (28, 100, 44, 76))
        with self.assertRaises(ValueError):
            wire.encode_quote(b's'*16, b'n'*16, 1,
                {'price': 1, 'catalog_version': 1, 'revision': 0})
        with self.assertRaises(ValueError):
            wire.encode_buy(b's'*16, b'r'*16, 4147,
                            {'instance': '00'*16, 'revision': 1, 'credits': 0})
        client = self.handshake()
        self.negotiate(client)
        with patch.object(self.relay, 'open_accounts', side_effect=OSError('unavailable')):
            quote = self.quote(client)
        self.assertEqual(quote[3:], (503, 4147, 0, 0, 0, bytes(32)))


if __name__ == '__main__':
    unittest.main()
