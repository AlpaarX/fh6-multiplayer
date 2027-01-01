"""Two-player private UDP relay. Loopback by default; no game-memory access."""
import argparse
from dataclasses import dataclass, replace
import json
import ipaddress
import socket
import time
from pose_protocol import POSE, LEAVE, Pose, encode, decode
import session_protocol as auxiliary


@dataclass
class Peer:
    address: tuple
    pose: Pose
    seen: float
    auxiliary_window: float = 0.
    auxiliary_count: int = 0


class Relay:
    def __init__(self, room, timeout=3.):
        self.room, self.timeout, self.peers = room, timeout, {}

    def wire_for(self, pose, recipient):
        pose = pose if recipient.wheel_phase is not None else replace(pose,wheel_phase=None,wheel_speed=(),steering=0.)
        compatible = pose if recipient.engine_rpm is not None else replace(pose, engine_rpm=None, engine_running=False)
        if not recipient.sampled_us:
            compatible = replace(compatible, sampled_us=0)
        return encode(compatible, self.room)

    def expire(self, now):
        outgoing = []
        for identity, peer in list(self.peers.items()):
            if now-peer.seen <= self.timeout:
                continue
            del self.peers[identity]
            bye = replace(peer.pose, kind=LEAVE, sequence=peer.pose.sequence+1)
            outgoing.extend((other.address, self.wire_for(bye,other.pose)) for other in self.peers.values())
        return outgoing

    def receive(self, data, address, now):
        outgoing = self.expire(now)
        if data.startswith(auxiliary.MAGIC):
            try:packet=auxiliary.decode(data,self.room)
            except ValueError:return outgoing
            old=self.peers.get(packet.peer)
            if not old or old.address!=address or old.pose.stream!=packet.stream:return outgoing
            if now-old.auxiliary_window>=1:
                old.auxiliary_window,old.auxiliary_count=now,0
            if old.auxiliary_count>=256:return outgoing
            old.auxiliary_count+=1
            if packet.kind==auxiliary.PING:
                outgoing.append((address,auxiliary.encode(replace(packet,kind=auxiliary.PONG),self.room)))
                return outgoing
            if packet.kind in (auxiliary.PONG,auxiliary.SERVER_STOP):return outgoing
            outgoing.extend((p.address,data) for key,p in self.peers.items() if key!=packet.peer)
            return outgoing
        try:
            pose = decode(data, self.room)
        except ValueError:
            return outgoing
        # The Host launcher always connects to its own relay over loopback.
        # A shared room key grants joining access, never the host role, even
        # before the host connects or after its previous identity expires.
        if pose.peer not in (1, 2):
            return outgoing
        if pose.peer == 1:
            try:
                if not ipaddress.ip_address(address[0]).is_loopback:
                    return outgoing
            except ValueError:
                return outgoing
        old = self.peers.get(pose.peer)
        if old and (old.address != address or old.pose.stream != pose.stream):
            return outgoing  # A live identity cannot be taken over.
        if old and pose.sequence <= old.pose.sequence:
            return outgoing
        if pose.kind == LEAVE:
            if old:
                del self.peers[pose.peer]
                outgoing.extend((p.address, self.wire_for(pose,p.pose)) for p in self.peers.values())
            return outgoing
        if not old and len(self.peers) >= 2:
            return outgoing
        if not old:
            outgoing.extend((address, self.wire_for(p.pose,pose)) for p in self.peers.values())
        self.peers[pose.peer] = Peer(address, pose, now,old.auxiliary_window if old else now,old.auxiliary_count if old else 0)
        outgoing.extend((p.address, self.wire_for(pose,p.pose)) for key, p in self.peers.items() if key != pose.peer)
        return outgoing


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=20067)
    parser.add_argument("--room", required=True, help="32 hexadecimal digits, shared by the two clients")
    args = parser.parse_args()
    try:
        room = bytes.fromhex(args.room)
        if len(room) != 16 or not 0 < args.port < 65536:
            raise ValueError()
    except ValueError:
        parser.error("invalid room key or port")
    relay = Relay(room)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((args.bind, args.port)); sock.settimeout(.1)
        print(json.dumps({"event": "relay_ready", "bind": args.bind, "port": sock.getsockname()[1]}), flush=True)
        previous = set()
        try:
            while True:
                now = time.monotonic()
                try:
                    data, address = sock.recvfrom(2048)
                    outgoing = relay.receive(data, address, now)
                except socket.timeout:
                    outgoing = relay.expire(now)
                for address, data in outgoing:
                    sock.sendto(data, address)
                current = set(relay.peers)
                if current != previous:
                    print(json.dumps({"event": "peers", "ids": sorted(current)}), flush=True)
                    previous = current
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
