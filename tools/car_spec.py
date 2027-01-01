"""Portable numeric car setup and the game's serialized livery stream."""
import math
import struct
import zlib
HEADER=struct.Struct('<8s6I')
BEGIN=struct.Struct('<4IQ')
CHUNK=struct.Struct('<QIHH')
ACK=struct.Struct('<QII')
PART_BYTES=0x258
BASE=HEADER.size+PART_BYTES
LIMIT=16*1024*1024
CHUNK_BYTES=1008

def validate(data):
    if not BASE<=len(data)<=LIMIT:raise ValueError('car spec size')
    magic,version,car_id,parts_size,appearance_size,flags,reserved=HEADER.unpack_from(data)
    if magic!=b'FH6SPEC1' or version!=1 or not 0<car_id<=1000000 or parts_size!=PART_BYTES or reserved or appearance_size!=len(data)-BASE or flags!=bool(appearance_size):raise ValueError('car spec header')
    parts=struct.unpack_from('<150I',data,HEADER.size)
    if parts[0]!=car_id or any(n>0x10000000 and n!=0xffffffff for n in parts[2:0x1a0//4]):raise ValueError('invalid part IDs')
    tuning=struct.unpack_from('<46f',data,HEADER.size+0x1a0)
    if not all(math.isfinite(x) and abs(x)<=1e6 for x in tuning):raise ValueError('invalid tuning')
    if appearance_size:
        p=data[BASE:]
        if len(p)<24 or p[:4]!=b'vlrc' or struct.unpack_from('<I',p,4)[0]!=2 or struct.unpack_from('<I',p,16)[0]!=car_id:raise ValueError('livery model/version')
    return car_id

def crc(data):return zlib.crc32(data)&0xffffffff

def chunks(data,revision):
    validate(data)
    for index,start in enumerate(range(0,len(data),CHUNK_BYTES)):
        part=data[start:start+CHUNK_BYTES]
        yield CHUNK.pack(revision,index,len(part),0)+part
