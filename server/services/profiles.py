#!/usr/bin/env python3
"""Private server save storage. Native save snapshots, never Xbox credentials."""
import argparse
import hashlib
import hmac
import json
import re
import sqlite3
import struct
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from .economy import EconomyError, EconomyStore, canonical
from .migrations import initialize, enable_wal
from .accounts import AccountDirectory, persistent_namespace
from ..players import PlayersError

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_CONFIG = ROOT / 'lan-room.json'
DEFAULT_DATABASE = ROOT / 'launcher-state/profiles.sqlite3'

MAGIC = b'FH6SAVE1'
EMPTY = MAGIC + struct.pack('<I', 0)
LIMIT = 64 * 1024 * 1024


def validate_snapshot(data):
    if not 12 <= len(data) <= LIMIT or data[:8] != MAGIC:
        raise ValueError('Invalid save snapshot')
    count, = struct.unpack_from('<I', data, 8)
    if count > 4096:
        raise ValueError('Too many save files')
    offset, paths = 12, set()
    for _ in range(count):
        if offset + 6 > len(data):
            raise ValueError('Truncated file header')
        namesize, size = struct.unpack_from('<HI', data, offset)
        offset += 6
        if not 0 < namesize < 512 or offset + namesize + size > len(data):
            raise ValueError('Invalid file size')
        name = data[offset:offset + namesize].decode('ascii')
        parts = name.split('/')
        # Windows path semantics, including ADS, devices, case aliases and trailing dots.
        if any(not re.fullmatch(r'[A-Za-z0-9_ .{}()=-]+', part) or
               part in ('.', '..') or part.endswith((' ', '.')) or
               part.split('.')[0].upper() in {'CON', 'PRN', 'AUX', 'NUL',
                   *(f'COM{i}' for i in range(1, 10)), *(f'LPT{i}' for i in range(1, 10))}
               for part in parts):
            raise ValueError('Unsafe save path')
        folded = name.casefold()
        if folded in paths or any(folded.startswith(p + '/') or p.startswith(folded + '/') for p in paths):
            raise ValueError('Aliased save path')
        paths.add(folded)
        offset += namesize + size
    if offset != len(data):
        raise ValueError('Trailing snapshot data')


class ProfileStore:
    def __init__(self, path):
        self.path = str(path)
        initialize(self.path, 'profiles')
        with self.connect() as db:
            enable_wal(db)

    @contextmanager
    def connect(self):
        db = sqlite3.connect(self.path, timeout=15)
        try:
            with db:
                yield db
        finally:
            db.close()

    def load(self, room, player):
        with self.connect() as db:
            db.execute('INSERT OR IGNORE INTO profiles(room,player,revision,snapshot) VALUES(?,?,0,?)',
                       (room, player, EMPTY))
            return db.execute('SELECT revision,snapshot FROM profiles WHERE room=? AND player=?',
                              (room, player)).fetchone()

    def save(self, room, player, revision, data):
        validate_snapshot(data)
        with self.connect() as db:
            result = db.execute('''UPDATE profiles SET snapshot=?, revision=revision+1,
                updated=CURRENT_TIMESTAMP WHERE room=? AND player=? AND revision=?''',
                (data, room, player, revision))
            return revision + 1 if result.rowcount == 1 else None


def handler(store, room_key, *, authoritative_economy=False, accounts=None):
    authoritative_economy = authoritative_economy or accounts is not None
    room_id = hashlib.sha256(bytes.fromhex(room_key)).hexdigest()
    if accounts is not None and accounts.namespace is not None:
        room_id = accounts.namespace
    economy = EconomyStore(store.path)

    class Handler(BaseHTTPRequestHandler):
        timeout = 20

        def log_message(self, *_):
            pass  # Requests contain private profile capabilities.

        def respond(self, code, data=b'', revision=None, content_type='application/octet-stream'):
            self.send_response(code)
            self.send_header('Content-Length', str(len(data)))
            self.send_header('Content-Type', content_type)
            self.send_header('Cache-Control', 'no-store')
            if revision is not None:
                self.send_header('ETag', str(revision))
            self.end_headers()
            self.wfile.write(data)

        def identity(self):
            room = self.headers.get('X-Room-Key', '')
            token = self.headers.get('Authorization', '')
            if (len(self.headers.get_all('X-Room-Key', [])) != 1 or
                    len(self.headers.get_all('Authorization', [])) != 1 or
                    not re.fullmatch(r'[0-9a-f]{32}', room) or not hmac.compare_digest(room, room_key) or
                    not re.fullmatch(r'Bearer [0-9a-f]{64}', token)):
                self.respond(403)
                return None
            self.account = None
            if accounts is not None:
                try:
                    self.account = accounts.authenticate(token[7:])
                except PlayersError:
                    self.json_response(503, {'error': 'Account directory unavailable'})
                    return None
                if self.account is None:
                    self.respond(403)
                    return None
                return self.account.player
            return hashlib.sha256(bytes.fromhex(token[7:])).hexdigest()

        def json_response(self, code, value):
            self.respond(code, canonical(value).encode(), content_type='application/json')

        def read_json(self):
            length = self.headers.get('Content-Length', '')
            if not length.isdecimal() or not 2 <= int(length) <= 4096 or self.headers.get('Transfer-Encoding'):
                raise EconomyError(400, 'Invalid transaction size')
            raw = self.rfile.read(int(length))
            if len(raw) != int(length):
                raise EconomyError(400, 'Truncated transaction')
            def unique(pairs):
                result = {}
                for key, value in pairs:
                    if key in result:
                        raise EconomyError(400, 'Duplicate transaction field')
                    result[key] = value
                return result
            try:
                return json.loads(raw, object_pairs_hook=unique)
            except (ValueError, UnicodeError, RecursionError) as error:
                raise EconomyError(400, 'Invalid transaction JSON') from error

        def do_GET(self):
            player = self.identity()
            if player is None:
                return
            if self.path == '/v1/account':
                if self.account is None:
                    self.json_response(403, {'error': 'Provisioned server account required'})
                    return
                try:
                    self.json_response(200, accounts.project(self.account, economy.load(room_id, player)))
                except sqlite3.Error:
                    self.json_response(503, {'error': 'Account storage unavailable'})
                return
            if self.path == '/v1/economy':
                self.json_response(200, economy.load(room_id, player))
                return
            if self.path == '/v1/economy/catalog':
                self.json_response(200, economy.catalog(room_id))
                return
            if self.path != '/v1/profile':
                self.respond(404)
                return
            if authoritative_economy:
                # Opaque snapshots cannot be safely merged into authoritative
                # credits/XP/garage. Refuse the old provider rather than silently
                # loading a second, client-controlled economy into the game.
                self.json_response(409, {'error': 'Native economy adapter required; snapshot profiles are disabled'})
                return
            revision, data = store.load(room_id, player)
            self.respond(200, data, revision)

        def do_PUT(self):
            player = self.identity()
            if player is None:
                return
            if self.path.startswith('/v1/economy') or self.path.startswith('/v1/admin') or authoritative_economy:
                self.json_response(403, {'error': 'Client state replacement is forbidden'})
                return
            if self.path != '/v1/profile':
                self.respond(404)
                return
            try:
                length = self.headers.get('Content-Length', '')
                revision = self.headers.get('If-Match', '')
                if not length.isdecimal() or not revision.isdecimal() or self.headers.get('Transfer-Encoding'):
                    raise ValueError('Missing length or revision')
                length, revision = int(length), int(revision)
                if not 12 <= length <= LIMIT or not 0 <= revision < 2**31 - 1:
                    raise ValueError('Size or revision out of range')
                data = self.rfile.read(length)
                if len(data) != length:
                    raise ValueError('Truncated request')
                next_revision = store.save(room_id, player, revision, data)
            except (ValueError, UnicodeError, struct.error):
                self.respond(400)
                return
            self.respond(409 if next_revision is None else 200, revision=next_revision)

        def do_POST(self):
            player = self.identity()
            if player is None:
                return
            operation = {'/v1/economy/buy': 'buy', '/v1/economy/claim': 'claim'}.get(self.path)
            if operation is None:
                self.json_response(403, {'error': 'Player administration is forbidden'})
                return
            try:
                result = economy.transact(room_id, player, operation, self.read_json())
            except EconomyError as error:
                self.json_response(error.code, {'error': str(error)})
                return
            except sqlite3.Error:
                self.json_response(503, {'error': 'Economy storage unavailable; retry the same request identifier'})
                return
            self.json_response(200, result)

    return Handler


def main():
    import json
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', type=Path, default=DEFAULT_CONFIG)
    parser.add_argument('--db', type=Path, default=DEFAULT_DATABASE)
    parser.add_argument('--bind', default='127.0.0.1')
    parser.add_argument('--port', type=int, default=20068)
    parser.add_argument('--authoritative-economy', action='store_true',
                        help='enable ledger-only mode; disables the incompatible opaque-snapshot game provider')
    parser.add_argument('--players-file', type=Path,
                        help='authenticate provisioned gameplay players; enables /v1/account')
    parser.add_argument('--xp-per-level', type=int, default=1000)
    args = parser.parse_args()
    room = json.loads(args.config.read_text())['room'].lower()
    if not re.fullmatch('[0-9a-f]{32}', room):
        parser.error('Room key must be 32 hexadecimal digits')
    args.db.parent.mkdir(parents=True, exist_ok=True)
    try:
        accounts = (AccountDirectory(args.players_file, room, xp_per_level=args.xp_per_level,
                                     namespace=persistent_namespace(args.db.parent))
                    if args.players_file else None)
        request_handler = handler(ProfileStore(args.db), room,
                                  authoritative_economy=args.authoritative_economy, accounts=accounts)
    except (PlayersError, ValueError):
        parser.error('Provisioned account directory or level policy is invalid')
    except sqlite3.DatabaseError:
        parser.error('Profile/economy storage is incompatible or unavailable; use a compatible database or restore a verified backup to a new path')
    server = ThreadingHTTPServer((args.bind, args.port), request_handler)
    args.db.chmod(0o600)
    print(f'Profile database: {args.db}; listening on {args.bind}:{args.port}', flush=True)
    print('Economy: server ledger; native snapshot profiles ' + ('DISABLED (economy adapter required)' if args.authoritative_economy or accounts else
          'enabled (legacy, not economy-enforced)'), flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == '__main__':
    main()
