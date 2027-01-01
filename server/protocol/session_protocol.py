"""Pointer-free auxiliary datagrams sharing the established pose identity."""
from dataclasses import dataclass
import hmac
import struct
import math
MAGIC=b'FH6AUX01'
CHAT,CHAT_ACK,SPEC_BEGIN,SPEC_CHUNK,SPEC_ACK=range(1,6)
IDENTITY,PING,PONG,STATS,SERVER_STOP=6,7,8,9,10
HEADER=struct.Struct('<8s16sIIQQI')
SPAWN,SPAWN_ACK=11,12
WORLD_RULES,WORLD_RULES_ACK=13,14
SKID=15
SKID_HEADER=struct.Struct('<QQ')
SKID_GEOMETRY=struct.Struct('<15fIIIf')
SKID_WHEEL_BYTES=4+2*SKID_GEOMETRY.size
SKID_BYTES=SKID_HEADER.size+4*SKID_WHEEL_BYTES

def _skid_geometry(data):
    values=SKID_GEOMETRY.unpack(data)
    left,right,normal,center,tangent=(values[i:i+3] for i in (0,3,6,9,12))
    color,material,layer,tilt=values[15:]
    del color
    if material>=4 or layer>255 or not 0<=tilt<=1.01:raise ValueError('invalid skid material')
    if not all(math.isfinite(v) for v in (*left,*right,*normal,*center,*tangent,tilt)):raise ValueError('invalid skid number')
    if not all(-1000000<=v<=1000000 for v in (*left,*right,*center)) or center[1]<=-1000:raise ValueError('invalid skid position')
    if any(abs(a-c)>2 or abs(b-c)>2 for a,b,c in zip(left,right,center)):raise ValueError('invalid skid edges')
    width=sum((a-b)**2 for a,b in zip(left,right))
    if not .0001<=width<=4 or not .95<=sum(v*v for v in normal)<=1.05 or not .95<=sum(v*v for v in tangent)<=1.05 or abs(sum(a*b for a,b in zip(normal,tangent)))>.2:raise ValueError('invalid skid basis')
    return center

def _validate_skid(data):
    if len(data)!=SKID_BYTES:raise ValueError('invalid skid frame size')
    recipient,sampled=SKID_HEADER.unpack_from(data)
    if not recipient or not 0<sampled<=9007199254740992:raise ValueError('invalid skid frame identity')
    updates=0
    for index in range(4):
        offset=SKID_HEADER.size+index*SKID_WHEEL_BYTES
        flags=struct.unpack_from('<I',data,offset)[0];updates|=flags
        if flags & ~15 or (flags & (2|8) and not flags & 1):raise ValueError('invalid skid flags')
        geometry=data[offset+4:offset+4+SKID_GEOMETRY.size]
        seed=data[offset+4+SKID_GEOMETRY.size:offset+SKID_WHEEL_BYTES]
        if flags & 1:center=_skid_geometry(geometry)
        elif any(geometry):raise ValueError('unexpected skid geometry')
        if flags & 8:
            start=_skid_geometry(seed)
            if sum((a-b)**2 for a,b in zip(center,start))>36:raise ValueError('invalid skid seed distance')
        elif any(seed):raise ValueError('unexpected skid seed')
    if not updates:raise ValueError('empty skid frame')
WORLD_POLICY=struct.Struct("<IIQQ")
WORLD_ACK=struct.Struct("<QQII")
SPAWN_DATA=struct.Struct('<Q15f')
ACK=struct.Struct('<IQQ')

@dataclass(frozen=True)
class Auxiliary:
    kind:int
    peer:int
    stream:int
    sequence:int
    data:bytes

def validate(p):
    for value,limit in ((p.peer,2**32),(p.stream,2**64),(p.sequence,2**64)):
        if type(value) is not int or not 0<value<limit:raise ValueError('invalid identity')
    if not isinstance(p.data,bytes) or len(p.data)>1024:raise ValueError('invalid payload')
    if p.kind==SKID:
        _validate_skid(p.data)
    elif p.kind in (CHAT,IDENTITY):
        if p.kind==IDENTITY and len(p.data)>96:raise ValueError('name too long')
        if not 0<len(p.data)<=512:raise ValueError('invalid chat size')
        try:text=p.data.decode('utf-8',errors='strict')
        except UnicodeDecodeError as exc:raise ValueError('invalid UTF-8') from exc
        if any(ord(c)<32 or ord(c)==127 for c in text):raise ValueError('chat control character')
    elif p.kind==WORLD_RULES:
        if p.peer!=1 or len(p.data)!=WORLD_POLICY.size:raise ValueError('invalid world policy source or size')
        version,flags,revision,recipient=WORLD_POLICY.unpack(p.data)
        if version!=1 or flags & ~1 or not revision or not recipient:raise ValueError('invalid world policy')
    elif p.kind==WORLD_RULES_ACK:
        if p.peer!=2 or len(p.data)!=WORLD_ACK.size:raise ValueError('invalid world acknowledgement source or size')
        revision,host_stream,flags,status=WORLD_ACK.unpack(p.data)
        if not revision or not host_stream or flags & ~1 or status>3:raise ValueError('invalid world acknowledgement')
    elif p.kind==SPAWN:
        from .pose_protocol import Pose,validate as validate_pose
        if p.peer!=1 or len(p.data)!=SPAWN_DATA.size:raise ValueError('invalid spawn owner or size')
        stream,*values=SPAWN_DATA.unpack(p.data)
        if not stream:raise ValueError('invalid spawn recipient')
        validate_pose(Pose(1,1,1,1,tuple(values[:3]),tuple(values[3:])))
    elif p.kind==SPAWN_ACK:
        if len(p.data)!=ACK.size:raise ValueError('invalid spawn ack')
        peer,stream,sequence=ACK.unpack(p.data)
        if peer!=1 or not stream or not sequence:raise ValueError('invalid spawn ack identity')
    elif p.kind==SERVER_STOP:
        if p.data:raise ValueError('invalid server stop')
    elif p.kind==STATS:
        if len(p.data)!=4:raise ValueError('invalid stats')
    elif p.kind in (PING,PONG):
        if len(p.data)!=8:raise ValueError('invalid ping')
    elif p.kind==CHAT_ACK:
        if len(p.data)!=ACK.size or not all(ACK.unpack(p.data)):raise ValueError('invalid chat ack')
    elif p.kind==SPEC_BEGIN:
        if len(p.data)!=24:raise ValueError('invalid spec manifest')
    elif p.kind==SPEC_CHUNK:
        if len(p.data)<16:raise ValueError('invalid spec chunk')
    elif p.kind==SPEC_ACK:
        if len(p.data)!=16:raise ValueError('invalid spec ack')
    else:raise ValueError('unknown auxiliary kind')
    return p

def encode(p,room):
    validate(p)
    if len(room)!=16:raise ValueError('room key size')
    return HEADER.pack(MAGIC,room,p.kind,p.peer,p.stream,p.sequence,len(p.data))+p.data

def decode(data,room):
    if len(data)<HEADER.size or len(room)!=16:raise ValueError('invalid packet size')
    magic,key,kind,peer,stream,sequence,n=HEADER.unpack_from(data)
    if magic!=MAGIC or not hmac.compare_digest(key,room) or n!=len(data)-HEADER.size:raise ValueError('wrong protocol, room or size')
    return validate(Auxiliary(kind,peer,stream,sequence,data[HEADER.size:]))
