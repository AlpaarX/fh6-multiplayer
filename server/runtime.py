"""Headless private relay. The server never creates a synthetic player/host."""
from collections import OrderedDict
from dataclasses import dataclass, replace
import json
import os
from pathlib import Path
import secrets
import socket
import tempfile
import time
from .protocol import pose_protocol as pose
from .protocol import session_protocol as auxiliary

STATUS_REQUEST = b'FH6STAT1'
STATUS_RESPONSE = b'FH6INFO1'


@dataclass
class Peer:
    address: tuple
    pose: pose.Pose
    seen: float
    auxiliary_window: float = 0.
    auxiliary_count: int = 0


class RateLimit:
    """Fixed-window per-source and global budgets with bounded source memory."""
    def __init__(self, per_source=4, global_limit=32, capacity=256):
        self.per_source, self.global_limit, self.capacity = per_source, global_limit, capacity
        self.sources = OrderedDict()
        self.window, self.count = -1, 0

    def allow(self, source, now):
        window = int(now)
        if window != self.window:
            self.window, self.count = window, 0
        if self.count >= self.global_limit:
            return False
        old_window, count = self.sources.get(source, (window, 0))
        if old_window != window:
            count = 0
        if count >= self.per_source:
            return False
        if source not in self.sources and len(self.sources) >= self.capacity:
            self.sources.popitem(last=False)
        self.sources[source] = (window, count + 1)
        self.sources.move_to_end(source)
        self.count += 1
        return True


class Relay:
    def __init__(self, config):
        self.config = config
        self.peers = {}
        self.status_limit = RateLimit()
        self.pose_limit = RateLimit(128, 512)

    def wire_for(self, value, recipient):
        value = value if recipient.wheel_phase is not None else replace(value, wheel_phase=None, wheel_speed=(), steering=0.)
        value = value if recipient.engine_rpm is not None else replace(value, engine_rpm=None, engine_running=False)
        if not recipient.sampled_us:
            value = replace(value, sampled_us=0)
        return pose.encode(value, self.config.room_key)

    def expire(self, now):
        outgoing = []
        for identity, peer in list(self.peers.items()):
            if now - peer.seen <= self.config.timeout_seconds:
                continue
            del self.peers[identity]
            bye = replace(peer.pose, kind=pose.LEAVE, sequence=min(peer.pose.sequence + 1, 2**64-1))
            outgoing.extend((p.address, self.wire_for(bye, p.pose)) for p in self.peers.values())
        return outgoing

    def public_status(self):
        return {'schema': 1, 'protocol': 1, 'name': self.config.name,
                'players': len(self.peers), 'capacity': self.config.capacity,
                'mode': 'dedicated-legacy', 'access': 'private-room-key'}

    def receive(self, data, address, now):
        outgoing = self.expire(now)
        if len(data) == 24 and data.startswith(STATUS_REQUEST):
            if self.config.status_enabled and self.status_limit.allow(address[0], now):
                payload = json.dumps(self.public_status(), ensure_ascii=False, separators=(',', ':')).encode('utf-8')
                response = STATUS_RESPONSE + data[8:] + payload
                if len(response) <= 1024:
                    outgoing.append((address, response))
            return outgoing
        if len(data) > 2048 or not self.pose_limit.allow(address[0], now):
            return outgoing
        if data.startswith(auxiliary.MAGIC):
            try:
                packet = auxiliary.decode(data, self.config.room_key)
            except ValueError:
                return outgoing
            owner = self.peers.get(packet.peer)
            if not owner or owner.address != address or owner.pose.stream != packet.stream:
                return outgoing
            if now - owner.auxiliary_window >= 1:
                owner.auxiliary_window, owner.auxiliary_count = now, 0
            if owner.auxiliary_count >= 128:
                return outgoing
            owner.auxiliary_count += 1
            if packet.kind == auxiliary.PING:
                outgoing.append((address, auxiliary.encode(replace(packet, kind=auxiliary.PONG), self.config.room_key)))
                return outgoing
            # A peer number/room key is never an administrative credential. Legacy
            # host rules/spawn would allow a remote client to impersonate the server.
            if packet.kind in (auxiliary.PONG, auxiliary.SERVER_STOP,
                               auxiliary.SPAWN, auxiliary.SPAWN_ACK,
                               auxiliary.WORLD_RULES, auxiliary.WORLD_RULES_ACK):
                return outgoing
            outgoing.extend((p.address, data) for identity, p in self.peers.items() if identity != packet.peer)
            return outgoing
        try:
            value = pose.decode(data, self.config.room_key)
        except ValueError:
            return outgoing
        if value.peer not in (1, 2):
            return outgoing
        old = self.peers.get(value.peer)
        if old and (old.address != address or old.pose.stream != value.stream or value.sequence <= old.pose.sequence):
            return outgoing
        if value.kind == pose.LEAVE:
            if old:
                del self.peers[value.peer]
                outgoing.extend((p.address, self.wire_for(value, p.pose)) for p in self.peers.values())
            return outgoing
        if not old and len(self.peers) >= self.config.capacity:
            return outgoing
        if not old:
            outgoing.extend((address, self.wire_for(p.pose, value)) for p in self.peers.values())
        self.peers[value.peer] = Peer(address, value, now,
                                     old.auxiliary_window if old else now,
                                     old.auxiliary_count if old else 0)
        outgoing.extend((p.address, self.wire_for(value, p.pose)) for identity, p in self.peers.items() if identity != value.peer)
        return outgoing

    def shutdown_packets(self):
        packets = []
        for peer in self.peers.values():
            notice = auxiliary.Auxiliary(auxiliary.SERVER_STOP, peer.pose.peer,
                                         peer.pose.stream, 1, b'')
            packets.append((peer.address, auxiliary.encode(notice, self.config.room_key)))
        return packets * 3


def write_state(config):
    """Configuration is authoritative; atomically record its effective world policy."""
    directory = config.state_directory
    directory.mkdir(parents=True, exist_ok=True)
    state = {'schema': 1, 'world': {'disable_ai': config.disable_ai,
                                  'spawn': config.spawn},
             'native_delivery': ('authenticated-control-v2' if config.mode == 'authenticated' else 'not-supported-by-legacy-clients')}
    fd, name = tempfile.mkstemp(prefix='.world-', dir=directory)
    try:
        with os.fdopen(fd, 'w', encoding='utf-8') as stream:
            json.dump(state, stream, sort_keys=True)
            stream.write('\n')
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(name, directory / 'world-state.json')
    finally:
        Path(name).unlink(missing_ok=True)


def run(config, stop):
    if config.mode == 'authenticated':
        from .auth import AuthRelay
        relay = AuthRelay(config)
    else:
        relay = Relay(config)
    session = secrets.token_hex(8)

    def log(event, level='info', **fields):
        levels = {'info': 0, 'warning': 1, 'error': 2}
        if levels[level] >= levels[config.log_level]:
            print(json.dumps({'event': event, 'level': level, 'session': session, **fields},
                             separators=(',', ':')), flush=True)

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        if hasattr(socket, 'SO_EXCLUSIVEADDRUSE'):
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        sock.bind((config.bind, config.port))
        sock.settimeout(.1)
        write_state(config)
        log('server_ready', bind=config.bind, port=sock.getsockname()[1], capacity=config.capacity,
            protocol=2 if config.mode == 'authenticated' else 1,
            mode='authenticated' if config.mode == 'authenticated' else 'dedicated-legacy')
        if config.mode == 'legacy' and (config.disable_ai or config.spawn is not None):
            log('native_world_delivery_unavailable', 'warning')
        previous = set()
        try:
            while not stop.is_set():
                try:
                    data, address = sock.recvfrom(2049)
                    outgoing = relay.receive(data, address, time.monotonic())
                except socket.timeout:
                    outgoing = relay.expire(time.monotonic())
                for address, packet in outgoing:
                    try:
                        sock.sendto(packet, address)
                    except OSError:
                        log('udp_send_failed', 'warning')
                current = set(relay.peers)
                if current != previous:
                    log('membership_changed', players=len(current))
                    previous = current
        finally:
            for address, packet in relay.shutdown_packets():
                try:
                    sock.sendto(packet, address)
                except OSError:
                    pass
            log('server_stopped', players=len(relay.peers))
