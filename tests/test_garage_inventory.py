"""Authenticated inventory pages: isolation, coherent revisions and hard bounds."""
import sqlite3
import unittest
from unittest.mock import patch
from tests import test_authenticated_server as auth_tests
from server.protocol import garage_protocol as garage
from server.services.accounts import account_player_id


class GarageInventoryTests(unittest.TestCase):
    setUp=auth_tests.AuthTests.setUp
    save_players=auth_tests.AuthTests.save_players
    hello=auth_tests.AuthTests.hello
    proof=auth_tests.AuthTests.proof
    handshake=auth_tests.AuthTests.handshake
    send=auth_tests.AuthTests.send
    decode_replies=auth_tests.AuthTests.decode_replies

    def populate(self,count=55):
        self.relay.open_accounts();store=self.relay.account_store
        room=self.relay.account_namespace;player=account_player_id(self.identities[0])
        with store.connect(write=True) as db:
            store.account(db,room,player)
            db.execute('UPDATE economy_accounts SET revision=7 WHERE room=? AND player=?',(room,player))
            db.executemany('INSERT INTO economy_cars(room,player,car,model,source) VALUES(?,?,?,?,?)',
                [(room,player,('%032x'%(i+1)),3176,'aa'*16) for i in range(count)])

    def page(self,client,revision=None,cursor=0,now=.1):
        raw=garage.REQUEST.pack(b'FH6GIQ01',b'n'*16,garage.UNKNOWN if revision is None else revision,cursor)
        replies=self.decode_replies(client,self.send(client,raw,now))
        reply=next(r for r in replies if r.startswith(b'FH6GIV01'))
        header=garage.HEADER.unpack_from(reply)
        rows=list(garage.CAR.iter_unpack(reply[garage.HEADER.size:]))
        return header,rows

    def test_bounded_pages_keep_identity_nonce_revision_count_and_sorted_instances(self):
        self.populate();client=self.handshake();header,rows=self.page(client)
        self.assertEqual(garage.HEADER.size,64)
        self.assertEqual(header,(b'FH6GIV01',client['sid'],b'n'*16,7,0,55,50,0))
        self.assertEqual(len(rows),50);self.assertLessEqual(64+len(rows)*20,1076)
        second,last=self.page(client,7,50,.2)
        self.assertEqual(second[3:],(7,50,55,5,0))
        self.assertEqual([x[0].hex() for x in rows+last],['%032x'%(i+1) for i in range(55)])
        same,rows=self.page(client,7,0,.3)
        self.assertEqual(same[3:],(7,0,55,0,304));self.assertFalse(rows)

    def test_account_isolation_empty_ledger_and_read_only_requests(self):
        self.populate();before=self.relay.account_store.load(self.relay.account_namespace,account_player_id(self.identities[0]))
        first=self.handshake();other=self.handshake(1,now=.2)
        header,rows=self.page(other,now=.3)
        self.assertEqual(header[3:],(0,0,0,0,0));self.assertFalse(rows)
        self.page(first,now=.4)
        self.assertEqual(self.relay.account_store.load(self.relay.account_namespace,account_player_id(self.identities[0])),before)

    def test_changed_revision_refuses_mixed_pages_and_out_of_range_cursor(self):
        self.populate();client=self.handshake();self.page(client)
        with self.relay.account_store.connect(write=True) as db:
            db.execute('UPDATE economy_accounts SET revision=8')
        header,rows=self.page(client,7,50,.2)
        self.assertEqual(header[3:],(8,50,55,0,409));self.assertFalse(rows)
        header,rows=self.page(client,8,100,.3)
        self.assertEqual(header[-1],409);self.assertFalse(rows)

    def test_malformed_requests_cannot_open_storage_or_override_account(self):
        client=self.handshake();valid=garage.REQUEST.pack(b'FH6GIQ01',b'n'*16,garage.UNKNOWN,0)
        cases=[valid[:-1],valid+b'!',valid+self.identities[1],
            garage.REQUEST.pack(b'FH6GIQ01',bytes(16),garage.UNKNOWN,0),
            garage.REQUEST.pack(b'FH6GIQ01',b'n'*16,garage.UNKNOWN,50),
            garage.REQUEST.pack(b'FH6GIQ01',b'n'*16,1,51),
            garage.REQUEST.pack(b'FH6GIQ01',b'n'*16,2**63,0)]
        for raw in cases:self.assertFalse(self.send(client,raw))
        self.assertIsNone(self.relay.account_store)

    def test_storage_failure_and_inventory_over_limit_fail_closed(self):
        self.populate(4097);client=self.handshake()
        header,rows=self.page(client)
        self.assertEqual(header[-1],413);self.assertEqual(header[5],4096);self.assertFalse(rows)
        with patch.object(self.relay.account_store,'garage_page',side_effect=sqlite3.OperationalError()):
            header,rows=self.page(client,now=.2)
            self.assertEqual(header[-1],503);self.assertFalse(rows)

    def test_encoder_rejects_incomplete_unsorted_zero_or_invalid_rows(self):
        page={'revision':1,'cursor':0,'total':1,'status':0,'cars':[{'id':'11'*16,'model':3176}]}
        self.assertEqual(len(garage.encode(b's'*16,b'n'*16,page)),84)
        for bad in ({**page,'cars':[]},{**page,'cars':[{'id':'00'*16,'model':3176}]},
                    {**page,'cars':[{'id':'11'*16,'model':0}]},{**page,'status':304},
                    {**page,'total':2,'cars':[{'id':'22'*16,'model':1},{'id':'11'*16,'model':1}]}):
            with self.assertRaises(ValueError):garage.encode(b's'*16,b'n'*16,bad)


if __name__=='__main__':unittest.main()
