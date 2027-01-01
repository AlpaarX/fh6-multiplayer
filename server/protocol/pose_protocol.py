"""Versioned two-peer pose datagrams; native row-basis avoids Euler guessing."""
from dataclasses import dataclass
import hmac
import math
import struct

MAGIC = b"FH6POSE1"
POSE, LEAVE = 1, 2
WIRE = struct.Struct("<8s16sIIQQI3f12f")
ENGINE = struct.Struct("<4sfI")
WHEELS = struct.Struct("<4s9f")
IDENTITY = (1., 0., 0., 0., 0., 1., 0., 0., 0., 0., 1., 0.)


@dataclass(frozen=True)
class Pose:
    peer: int
    stream: int
    sequence: int
    car_id: int
    position: tuple
    basis: tuple
    kind: int = POSE
    sampled_us: int = 0
    engine_rpm: float | None = None
    engine_running: bool = False
    wheel_phase: tuple | None = None
    wheel_speed: tuple = ()
    steering: float = 0.


def validate(pose):
    if type(pose.sampled_us) is not int or not 0 <= pose.sampled_us <= 2**53:
        raise ValueError("invalid sample timestamp")
    if pose.engine_rpm is not None and (not pose.sampled_us or
            not math.isfinite(pose.engine_rpm) or not 0 <= pose.engine_rpm <= 30000 or
            type(pose.engine_running) is not bool):
        raise ValueError("invalid engine extension")
    if pose.wheel_phase is not None:
        if (pose.engine_rpm is None or len(pose.wheel_phase)!=4 or len(pose.wheel_speed)!=4 or
                not math.isfinite(pose.steering) or abs(pose.steering)>1.6 or
                any(not math.isfinite(x) or abs(x)>3.142 for x in pose.wheel_phase) or
                any(not math.isfinite(x) or abs(x)>2000 for x in pose.wheel_speed)):
            raise ValueError("invalid wheel extension")
    for value, limit in ((pose.peer, 2**32), (pose.stream, 2**64), (pose.sequence, 2**64)):
        if type(value) is not int or not 0 < value < limit:
            raise ValueError("invalid identity/sequence")
    if type(pose.car_id) is not int or not 0 <= pose.car_id < 2**32 or pose.kind not in (POSE, LEAVE):
        raise ValueError("invalid car/kind")
    if len(pose.position) != 3 or len(pose.basis) != 12:
        raise ValueError("invalid transform size")
    if not all(math.isfinite(x) for x in (*pose.position, *pose.basis)):
        raise ValueError("non-finite transform")
    if any(abs(x) > 1_000_000 for x in pose.position) or pose.position[1] <= -1000:
        raise ValueError("position outside world bounds")
    axes = [pose.basis[i:i+3] for i in (0, 4, 8)]
    if any(abs(pose.basis[i]) > .01 for i in (3, 7, 11)):
        raise ValueError("invalid basis padding")
    if any(abs(sum(x*x for x in axis)-1) > .05 for axis in axes):
        raise ValueError("non-unit basis")
    if any(abs(sum(a*b for a, b in zip(axes[i], axes[j]))) > .05 for i, j in ((0, 1), (0, 2), (1, 2))):
        raise ValueError("non-orthogonal basis")
    a, b, c = axes
    determinant = a[0]*(b[1]*c[2]-b[2]*c[1])-a[1]*(b[0]*c[2]-b[2]*c[0])+a[2]*(b[0]*c[1]-b[1]*c[0])
    if determinant < .95:
        raise ValueError("reflected basis")
    return pose


def encode(pose, room):
    validate(pose)
    if len(room) != 16:
        raise ValueError("room key must be 16 bytes")
    data = WIRE.pack(MAGIC, room, pose.kind, pose.peer, pose.stream, pose.sequence,
                     pose.car_id, *pose.position, *pose.basis)
    if pose.sampled_us:
        data += struct.pack("<Q", pose.sampled_us)
    if pose.engine_rpm is not None:
        data += ENGINE.pack(b"ENG1", pose.engine_rpm, pose.engine_running)
    if pose.wheel_phase is not None:
        data += WHEELS.pack(b"WHE1",pose.steering,*pose.wheel_phase,*pose.wheel_speed)
    return data


def decode(data, room):
    if len(data) not in (WIRE.size, WIRE.size+8, WIRE.size+8+ENGINE.size, WIRE.size+8+ENGINE.size+WHEELS.size) or len(room) != 16:
        raise ValueError("invalid datagram size/key")
    magic, key, kind, peer, stream, sequence, car, *values = WIRE.unpack(data[:WIRE.size])
    if magic != MAGIC or not hmac.compare_digest(key, room):
        raise ValueError("wrong protocol/room")
    sampled_us = struct.unpack("<Q", data[WIRE.size:WIRE.size+8])[0] if len(data)>WIRE.size else 0
    if len(data)>WIRE.size and not sampled_us:
        raise ValueError("empty timestamp extension")
    rpm, running = None, False
    if len(data) >= WIRE.size+8+ENGINE.size:
        tag, rpm, state = ENGINE.unpack(data[WIRE.size+8:WIRE.size+8+ENGINE.size])
        if tag != b"ENG1" or state not in (0, 1):
            raise ValueError("invalid engine extension")
        running = bool(state)
    phases,speeds,steering=None,(),0.
    if len(data)==WIRE.size+8+ENGINE.size+WHEELS.size:
        tag,steering,*wheel_values=WHEELS.unpack(data[-WHEELS.size:])
        if tag!=b"WHE1":raise ValueError("invalid wheel extension")
        phases,speeds=tuple(wheel_values[:4]),tuple(wheel_values[4:])
    return validate(Pose(peer, stream, sequence, car, tuple(values[:3]), tuple(values[3:]), kind, sampled_us, rpm, running, phases,speeds,steering))
