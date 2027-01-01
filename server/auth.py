"""Protocol-2 provisioned PSK admission, authenticated transport and server control.

No encryption and no administrative endpoint. Never interprets legacy raw gameplay.
"""
from collections import OrderedDict
from dataclasses import dataclass
import hashlib
import hmac
import json
import math
import secrets
import struct
import sqlite3
from pathlib import Path
from .players import load_players, PlayersError
from .protocol import pose_protocol as pose
from .protocol import session_protocol as auxiliary
from .runtime import Relay, RateLimit, STATUS_REQUEST, STATUS_RESPONSE
from .services.accounts import AccountIdentity, account_player_id, persistent_namespace, project_account
from .services.economy import EconomyStore, EconomyError
from .services.catalogue import load_catalogue
from .protocol import account_protocol, car_protocol, garage_protocol, purchase_protocol

SUPPORTED_BUILD = bytes.fromhex('b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5')
HELLO = struct.Struct('<8s16s16sI32s')
ACCEPT = struct.Struct('<8s16s16s16sIQ16s')
ENVELOPE = struct.Struct('<8s16sQI')
CONTROL = struct.Struct('<8sQQQII3f12f')
ACK = struct.Struct('<8sQQQIII')
RENEW = struct.Struct('<8s16sQ')
RENEWED = struct.Struct('<8s16sQI')
CAPABILITIES = struct.Struct('<8s16sIII')
CAPABILITIES_REPLY = struct.Struct('<8s16sIIII')
# Claims describe implemented transport features, never unverified native APIs.
CAP_WORLD_CONTROL = 1
CAP_AUTH_RENEWAL = 2
CAP_OWNED_CARS = 4
CAP_GARAGE = 8
CAP_PURCHASE = 16
CAP_PAINT = 32
CAP_SUPPORTED = CAP_WORLD_CONTROL | CAP_AUTH_RENEWAL | CAP_OWNED_CARS | CAP_GARAGE | CAP_PURCHASE | CAP_PAINT
CLOSE = b'FH6BYE02'


def mac(key, data):
    return hmac.new(key, data, hashlib.sha256).digest()


def derive(key, label, client_nonce, server_nonce, session):
    return mac(key, label + client_nonce + server_nonce + session)


def envelope(key, session, sequence, payload):
    if not 0 < sequence < 2**64 or not 1 <= len(payload) <= 1076:
        raise ValueError('invalid secure payload')
    body = ENVELOPE.pack(b'FH6SEC02', session, sequence, len(payload)) + payload
    return body + mac(key, body)


def open_envelope(key, data, session, previous):
    if len(data) < 69 or len(data) > 1144:
        raise ValueError('invalid secure size')
    magic, identity, sequence, length = ENVELOPE.unpack_from(data)
    if magic != b'FH6SEC02' or identity != session or not previous < sequence < 2**64 or not 1 <= length <= 1076 or len(data) != 68 + length:
        raise ValueError('invalid secure header')
    if not hmac.compare_digest(mac(key, data[:-32]), data[-32:]):
        raise ValueError('invalid secure tag')
    return sequence, data[36:-32]


@dataclass
class Challenge:
    hello: bytes
    address: tuple
    server_nonce: bytes
    cookie: bytes
    created: float


@dataclass
class Session:
    identity: bytes
    key: bytes
    address: tuple
    session: bytes
    slot: int
    incoming_key: bytes
    outgoing_key: bytes
    accept: bytes
    proof_digest: bytes
    created: float
    seen: float
    auth_deadline: float
    renewal_counter: int = 0
    renewal_nonce: bytes = b''
    renewed_at: float = 0.
    receive_sequence: int = 0
    send_sequence: int = 0
    stream: int = 0
    control_sent: float = -1e30
    acknowledged: bool = False
    car_instance: str = ''
    car_model: int = 0
    car_stream: int = 0
    capabilities: int = 0


class AuthRelay:
    def __init__(self, config):
        self.config = config
        self.legacy = Relay(config)
        self.sessions = {}
        self.challenges = OrderedDict()
        self.epoch = secrets.randbits(64) or 1
        self.revision = 1
        self.handshake_limit = RateLimit(8, 64, 256)
        self.secure_limit = RateLimit(256, 1024, 256)
        self.status_limit = RateLimit()
        self.players = load_players(config.players_file)
        self.players_checked = -1e30
        self.account_store = None
        self.account_namespace = None
        self.account_requests = RateLimit(4, 16, 256)
        self.car_requests = RateLimit(4, 16, 256)
        self.garage_requests = RateLimit(4,16,256)
        self.purchase_quotes = RateLimit(4, 16, 256)
        self.purchase_intents = RateLimit(4, 16, 256)

    @property
    def peers(self):
        return {s.slot: s for s in self.sessions.values()}

    def public_status(self):
        return {'schema': 1, 'protocol': 2, 'name': self.config.name,
                'players': len(self.sessions), 'capacity': self.config.capacity,
                'mode': 'authenticated', 'access': 'provisioned-psk'}

    def wrap(self, session, payload):
        if session.send_sequence >= 2**64-1:
            # Never reset a direction counter or let one exhausted session stop
            # the server. The next expiry pass releases this session/slot.
            session.auth_deadline = 0.
            return None
        session.send_sequence += 1
        return (session.address, envelope(session.outgoing_key, session.session,
                                          session.send_sequence, payload))

    def wrap_legacy(self, outgoing):
        sessions = {s.address: s for s in self.sessions.values()}
        packets = [self.wrap(sessions[address], payload) for address, payload in outgoing if address in sessions]
        return [packet for packet in packets if packet is not None]

    def remove(self, session):
        self.sessions.pop(session.session, None)
        old = self.legacy.peers.pop(session.slot, None)
        if old is None:
            return []
        bye = pose.encode(pose.Pose(old.pose.peer, old.pose.stream,
                                    min(old.pose.sequence+1, 2**64-1), old.pose.car_id,
                                    old.pose.position, old.pose.basis, pose.LEAVE), self.config.room_key)
        # Recipients can always read the base 112-byte legacy leave.
        packets = [self.wrap(other, bye) for other in self.sessions.values()]
        return [packet for packet in packets if packet is not None]

    def state(self, session):
        if self.config.spawn is None:
            position, basis = (0., 0., 0.), pose.IDENTITY
        else:
            x, y, z, heading = self.config.spawn
            c, s = math.cos(heading), math.sin(heading)
            position, basis = (x, y, z), (c, 0., -s, 0., 0., 1., 0., 0., s, 0., c, 0.)
        return CONTROL.pack(b'FH6CTL02', self.epoch, self.revision, session.stream,
                            int(self.config.disable_ai), int(self.config.spawn is not None),
                            *position, *basis)

    def expire(self, now):
        outgoing = []
        if now-self.players_checked >= 1:
            self.players_checked = now
            try:
                self.players = load_players(self.config.players_file)
            except PlayersError:
                self.players = {}  # Invalid/missing revocation data fails closed.
        for session in list(self.sessions.values()):
            player = self.players.get(session.identity)
            if not player or not player.enabled or not hmac.compare_digest(player.key, session.key) or now-session.seen >= 3 or now >= session.auth_deadline:
                outgoing.extend(self.remove(session))
        for cookie, challenge in list(self.challenges.items()):
            if now-challenge.created >= 5:
                del self.challenges[cookie]
        outgoing.extend(self.wrap_legacy(self.legacy.expire(now)))
        for session in self.sessions.values():
            interval = 1. if session.acknowledged else .25
            if session.stream and now-session.control_sent >= interval:
                outgoing.append(self.wrap(session, self.state(session)))
                session.control_sent = now
        for session in list(self.sessions.values()):
            if session.auth_deadline <= now:
                outgoing.extend(self.remove(session))
        return [packet for packet in outgoing if packet is not None]

    def handshake(self, data, address, now):
        if not self.handshake_limit.allow(address[0], now):
            return []
        if len(data) == HELLO.size and data[:8] == b'FH6HEL02':
            _, identity, nonce, protocol, build = HELLO.unpack(data)
            player = self.players.get(identity)
            if protocol != 2 or build != SUPPORTED_BUILD or not any(nonce) or not player or not player.enabled:
                return []
            if any(s.identity == identity for s in self.sessions.values()):
                return []
            for challenge in self.challenges.values():
                if challenge.hello == data and challenge.address == address:
                    return [(address, b'FH6CHL02' + nonce + challenge.server_nonce + challenge.cookie)]
            if len(self.challenges) >= 256:
                return []
            server_nonce, cookie = secrets.token_bytes(16), secrets.token_bytes(32)
            self.challenges[cookie] = Challenge(data, address, server_nonce, cookie, now)
            return [(address, b'FH6CHL02' + nonce + server_nonce + cookie)]
        if len(data) != 156 or data[:8] != b'FH6PRF02':
            return []
        digest = hashlib.sha256(data).digest()
        for session in self.sessions.values():
            if now-session.created < 5 and session.address == address and hmac.compare_digest(digest, session.proof_digest):
                return [(address, session.accept)]
        hello = b'FH6HEL02' + data[8:76]
        server_nonce, cookie, proof = data[76:92], data[92:124], data[124:]
        challenge = self.challenges.get(cookie)
        if not challenge or challenge.address != address or challenge.hello != hello or challenge.server_nonce != server_nonce or now-challenge.created >= 5:
            return []
        _, identity, nonce, protocol, build = HELLO.unpack(hello)
        player = self.players.get(identity)
        if not player or not player.enabled or not hmac.compare_digest(proof, mac(player.key, b'FH6MP-client-v2' + hello + server_nonce + cookie)):
            return []
        # Allocate only after proof; challenges never reserve player capacity.
        if len(self.sessions) >= self.config.capacity or any(s.identity == identity or s.address == address for s in self.sessions.values()):
            return []
        slot = next(i for i in (1, 2) if all(s.slot != i for s in self.sessions.values()))
        identifier = secrets.token_bytes(16)
        while identifier in self.sessions or not any(identifier):
            identifier = secrets.token_bytes(16)
        body = ACCEPT.pack(b'FH6ACC02', nonce, server_nonce, identifier, slot,
                           self.epoch, self.config.room_key)
        accept = body + mac(player.key, b'FH6MP-server-v2' + body)
        session = Session(identity, player.key, address, identifier, slot,
                          derive(player.key, b'FH6MP-c2s-v2', nonce, server_nonce, identifier),
                          derive(player.key, b'FH6MP-s2c-v2', nonce, server_nonce, identifier),
                          accept, digest, now, now, now+600, renewed_at=now)
        self.sessions[identifier] = session
        del self.challenges[cookie]
        return [(address, accept)]

    def inner(self, session, payload, now):
        if payload.startswith(b'FH6PCQ01'):
            try:
                nonce, model = purchase_protocol.decode_quote(payload)
            except ValueError:
                return False, []
            if not session.capabilities & CAP_PURCHASE:
                return False, []
            if not self.purchase_quotes.allow(session.identity, now):
                return True, []
            status, quote, server_id = purchase_protocol.OK, None, None
            try:
                self.open_accounts()
                # Transport room keys rotate after restart. Bind the durable
                # client journal to the persistent ledger namespace instead.
                server_id = hashlib.sha256(b'FH6/purchase-server/v1\0' + self.account_namespace.encode('ascii')).digest()
                player = account_player_id(session.identity)
                # A quote reads price/version and account revision from one
                # snapshot. It neither creates an account nor reserves funds.
                with self.account_store.connect() as db:
                    db.execute('BEGIN')
                    entry = db.execute('SELECT price,version,enabled FROM economy_catalog WHERE room=? AND model=?',
                                       (self.account_namespace, model)).fetchone()
                    if entry is None or not entry[2]:
                        raise EconomyError(403, 'Car is not available in the server catalogue')
                    account = db.execute('SELECT revision FROM economy_accounts WHERE room=? AND player=?',
                                         (self.account_namespace, player)).fetchone()
                    quote = {'price': entry[0], 'catalog_version': entry[1],
                             'revision': account[0] if account else 0}
                reply = purchase_protocol.encode_quote(session.session, nonce, model, quote, server_id=server_id)
            except EconomyError as error:
                status = error.code
            except (OSError, sqlite3.Error, ValueError):
                status = purchase_protocol.UNAVAILABLE
            if status:
                reply = purchase_protocol.encode_quote(session.session, nonce, model, status=status, server_id=server_id)
            return True, [self.wrap(session, reply)]
        if payload.startswith((b'FH6PBQ01',b'FH6PBQ02')):
            painted=payload.startswith(b'FH6PBQ02')
            try:
                if painted:
                    request, revision, catalog_version, model, paint_kind, paint_index = purchase_protocol.decode_buy_paint(payload)
                else:request, revision, catalog_version, model = purchase_protocol.decode_buy(payload)
            except ValueError:
                return False, []
            if not session.capabilities & CAP_PURCHASE:
                return False, []
            if painted and not session.capabilities & CAP_PAINT:return False,[]
            if not self.purchase_intents.allow(session.identity, now):
                return True, []
            status = purchase_protocol.OK
            try:
                self.open_accounts()
                player = account_player_id(session.identity)
                body={'request': request.hex(), 'revision': revision, 'catalog_version': catalog_version, 'model': model}
                if painted:body.update(paint_kind=paint_kind,paint_index=paint_index)
                state = self.account_store.transact(self.account_namespace, player, 'buy', body)
                # Use the ORIGINAL stored transaction response, not a fresh
                # account lookup: a lost-response retry must replay the same
                # receipt even after later purchases or revocation of this car.
                # This is EconomyStore.transact's deterministic instance ID;
                # verify it exists in that committed response before replying.
                instance = hashlib.sha256((self.account_namespace + player + request.hex()).encode()).hexdigest()[:32]
                if not any(car['id'] == instance and car['model'] == model and
                           (not painted or car.get('paint_kind')==paint_kind and car.get('paint_index')==paint_index)
                           for car in state['cars']):
                    raise ValueError('Committed purchase instance missing')
                receipt = {'instance': instance, 'revision': state['revision'], 'credits': state['credits']}
                reply = purchase_protocol.encode_buy(session.session, request, model, receipt)
            except EconomyError as error:
                status = error.code
            except (OSError, sqlite3.Error, ValueError):
                # A storage/transport uncertainty never tells the client to
                # mint a new ID. Its durable original intent remains retryable.
                status = purchase_protocol.UNAVAILABLE
            if status:
                reply = purchase_protocol.encode_buy(session.session, request, model, status=status)
            return True, [self.wrap(session, reply)]
        if payload.startswith((b'FH6GIQ01',b'FH6GIQ02')):
            painted=payload.startswith(b'FH6GIQ02')
            if painted and not session.capabilities & CAP_PAINT:return False,[]
            try:nonce,revision,cursor=garage_protocol.decode(payload,painted)
            except ValueError:return False,[]
            if not self.garage_requests.allow(session.identity,now):return True,[]
            try:
                self.open_accounts()
                page=self.account_store.garage_page(self.account_namespace,
                    account_player_id(session.identity),revision,cursor,painted)
                reply=garage_protocol.encode(session.session,nonce,page,painted)
            except (OSError,sqlite3.Error,ValueError):
                reply=garage_protocol.encode(session.session,nonce,
                    {'revision':0,'cursor':cursor,'total':0,'status':503,'cars':[]},painted)
            return True,[self.wrap(session,reply)]
        if payload.startswith(b'FH6CUQ01'):
            try:
                nonce, stream, model, instance = car_protocol.decode(payload)
            except ValueError:
                return False, []
            if not self.car_requests.allow(session.identity, now):
                return True, []
            status, car = car_protocol.OK, None
            outgoing = []
            try:
                if session.stream and session.stream != stream:
                    status = car_protocol.CONFLICT
                elif self.config.enforce_owned_cars:
                    self.open_accounts()
                    car = self.account_store.owned_car(self.account_namespace,
                        account_player_id(session.identity), model, instance)
            except EconomyError as error:
                status = error.code
            except (OSError, sqlite3.Error, ValueError):
                status = car_protocol.UNAVAILABLE
            if self.config.enforce_owned_cars:
                if car is not None and status == car_protocol.OK:
                    # Retire any old remote vehicle before changing instances.
                    if (session.car_instance, session.car_model, session.car_stream) != (car['id'], model, stream):
                        outgoing.extend(self.withdraw_car(session))
                    session.car_instance, session.car_model, session.car_stream = car['id'], model, stream
                else:
                    outgoing.extend(self.withdraw_car(session))
            reply = car_protocol.encode(session.session, nonce, stream,
                self.config.enforce_owned_cars, car, status)
            return True, outgoing+[self.wrap(session, reply)]
        if payload.startswith(b'FH6ACQ01'):
            try:
                nonce = account_protocol.request_nonce(payload)
            except ValueError:
                return False, []
            if not self.account_requests.allow(session.identity, now):
                return True, []
            player = self.players.get(session.identity)
            if player is None or not player.enabled:
                return False, []
            try:
                self.open_accounts()
                identity = AccountIdentity(account_player_id(session.identity), player.display_name)
                state = self.account_store.load(self.account_namespace, identity.player)
                # Same projection policy as the account HTTP service's default.
                state = project_account(identity, state, self.config.account_xp_per_level)
                reply = account_protocol.encode(session.session, nonce, state)
            except (OSError, sqlite3.Error, ValueError):
                reply = b'FH6ACE01'+session.session+nonce+struct.pack('<I', 503)
            return True, [self.wrap(session, reply)]
        if payload.startswith(b'FH6CAP02'):
            if len(payload) != CAPABILITIES.size:
                return False, []
            _, nonce, version, supported, required = CAPABILITIES.unpack(payload)
            if not any(nonce):
                return False, []
            selected = supported & CAP_SUPPORTED
            needed = CAP_OWNED_CARS if self.config.enforce_owned_cars else 0
            status = 2 if version != 1 or required & ~supported else 1 if required & ~selected or needed & ~selected else 0
            reply = CAPABILITIES_REPLY.pack(b'FH6CPO02', nonce, 1, CAP_SUPPORTED, selected, status)
            session.capabilities = selected if status == 0 else 0
            # Idempotent; retries use fresh outer sequences. Only the negotiated
            # feature set is recorded; no stream, native work, control revision
            # or authorization deadline is changed.
            return True, [self.wrap(session, reply)]
        if payload.startswith(b'FH6REN02'):
            if len(payload) != RENEW.size or not session.stream:
                return False, []
            _, nonce, counter = RENEW.unpack(payload)
            if not any(nonce):
                return False, []
            extended = False
            if counter == session.renewal_counter and nonce == session.renewal_nonce:
                # A lost acceptance can be retried, but never restarts its lifetime.
                pass
            elif counter == session.renewal_counter+1 and now-session.renewed_at >= 30:
                session.auth_deadline = now+600
                session.renewal_counter = counter
                session.renewal_nonce = nonce
                session.renewed_at = now
                extended = True
            else:
                return False, []
            remaining_ms = 600000 if extended else max(1, min(600000, int((session.auth_deadline-now)*1000)))
            acceptance = RENEWED.pack(b'FH6RNO02', nonce, counter, remaining_ms)
            return True, [self.wrap(session, acceptance)]
        if payload == CLOSE:
            return True, self.remove(session)
        if payload.startswith(b'FH6ACK02'):
            if len(payload) != ACK.size:
                return False, []
            _, epoch, revision, stream, world_status, flags, spawn_status = ACK.unpack(payload)
            if not session.stream or epoch != self.epoch or revision != self.revision or stream != session.stream or world_status > 3 or spawn_status > 3 or flags > 1 or (world_status == 1 and flags != int(self.config.disable_ai)):
                return False, []
            session.acknowledged = world_status != 0 and (self.config.spawn is None or spawn_status != 0)
            return True, []
        if payload.startswith(auxiliary.MAGIC):
            try:
                packet = auxiliary.decode(payload, self.config.room_key)
            except ValueError:
                return False, []
            if packet.peer != session.slot or not session.stream or packet.stream != session.stream or packet.kind in (auxiliary.SERVER_STOP, auxiliary.SPAWN, auxiliary.SPAWN_ACK, auxiliary.WORLD_RULES, auxiliary.WORLD_RULES_ACK):
                return False, []
            if self.config.enforce_owned_cars and packet.kind in (auxiliary.SPEC_BEGIN,
                    auxiliary.SPEC_CHUNK, auxiliary.SPEC_ACK, auxiliary.SKID):
                if not self.car_allowed(session, session.stream, session.car_model):
                    return True, self.withdraw_car(session)
                # Client tuning/livery blobs are not server-approved assets.
                # Enforced sessions use the existing stock remote-model route
                # until a separate server-owned customization contract exists.
                if packet.kind in (auxiliary.SPEC_BEGIN, auxiliary.SPEC_CHUNK):
                    return True, []
        else:
            try:
                value = pose.decode(payload, self.config.room_key)
            except ValueError:
                return False, []
            if value.peer != session.slot or (session.stream and value.stream != session.stream):
                return False, []
            if self.config.enforce_owned_cars and value.kind == pose.POSE:
                if not self.car_allowed(session, value.stream, value.car_id):
                    return True, self.withdraw_car(session)
            session.stream = value.stream
        outgoing = self.wrap_legacy(self.legacy.receive(payload, session.address, now))
        return True, outgoing

    def open_accounts(self):
        if self.account_store is None:
            self.config.state_directory.mkdir(parents=True, exist_ok=True)
            namespace = persistent_namespace(self.config.state_directory)
            store = EconomyStore(self.config.state_directory/'profiles.sqlite3')
            (self.config.state_directory/'profiles.sqlite3').chmod(0o600)
            if self.config.catalogue == 'autoshow':
                manifest = load_catalogue(Path(__file__).parent/'data/autoshow-b8c18ec8.json')
                if manifest['game_sha256'] != SUPPORTED_BUILD.hex():
                    raise ValueError('Autoshow catalogue does not match the supported game build')
                store.import_catalog(namespace, manifest['models'])
            self.account_namespace, self.account_store = namespace, store

    def car_allowed(self, session, stream, model):
        if not session.car_instance or session.car_stream != stream or session.car_model != model:
            return False
        try:
            self.open_accounts()
            self.account_store.owned_car(self.account_namespace, account_player_id(session.identity),
                                         model, session.car_instance)
            return True
        except (OSError, sqlite3.Error, ValueError):
            return False

    def withdraw_car(self, session):
        """Remove only the remote vehicle, retaining the authenticated account."""
        session.car_instance, session.car_model, session.car_stream = '', 0, 0
        old = self.legacy.peers.pop(session.slot, None)
        if old is None:
            return []
        bye = pose.encode(pose.Pose(old.pose.peer, old.pose.stream,
            min(old.pose.sequence+1, 2**64-1), old.pose.car_id,
            old.pose.position, old.pose.basis, pose.LEAVE), self.config.room_key)
        return [packet for other in self.sessions.values() if other is not session
                if (packet := self.wrap(other, bye)) is not None]

    def receive(self, data, address, now):
        outgoing = self.expire(now)
        if len(data) == 24 and data.startswith(STATUS_REQUEST):
            if self.config.status_enabled and self.status_limit.allow(address[0], now):
                payload = json.dumps(self.public_status(), ensure_ascii=False, separators=(',', ':')).encode()
                outgoing.append((address, STATUS_RESPONSE + data[8:] + payload))
            return outgoing
        if data[:8] in (b'FH6HEL02', b'FH6PRF02'):
            return outgoing + self.handshake(data, address, now)
        if len(data) < 69 or len(data) > 1144 or data[:8] != b'FH6SEC02' or not self.secure_limit.allow(address[0], now):
            return outgoing
        session = self.sessions.get(data[8:24])
        if not session or session.address != address:
            return outgoing
        try:
            sequence, payload = open_envelope(session.incoming_key, data, session.session, session.receive_sequence)
        except ValueError:
            return outgoing
        valid, reply = self.inner(session, payload, now)
        if valid:
            session.receive_sequence = sequence
            session.seen = now
        outgoing.extend(reply)
        # First valid pose/leave enables policy even when no other player exists.
        if valid and session.session in self.sessions and session.stream and session.control_sent < -1e20:
            outgoing.append(self.wrap(session, self.state(session)))
            session.control_sent = now
        if session.session in self.sessions and session.auth_deadline <= now:
            outgoing.extend(self.remove(session))
        return [packet for packet in outgoing if packet is not None]

    def shutdown_packets(self):
        packets = []
        for session in self.sessions.values():
            notice = auxiliary.Auxiliary(auxiliary.SERVER_STOP, session.slot,
                                         session.stream or 1, 1, b'')
            for _ in range(3):
                packets.append(self.wrap(session, auxiliary.encode(notice, self.config.room_key)))
        return [packet for packet in packets if packet is not None]
