"""Bounded, revision-consistent server garage pages inside the PSK envelope."""
import struct
REQUEST=struct.Struct('<8s16sQI')
HEADER=struct.Struct('<8s16s16sQIIII')
CAR=struct.Struct('<16sI')
PAINT_CAR=struct.Struct('<16sIII')
PAGE=50
PAINT_PAGE=36
LIMIT=4096
UNKNOWN=2**64-1


def decode(data,paint=False):
    if len(data)!=REQUEST.size:raise ValueError('Invalid garage request size')
    magic,nonce,revision,cursor=REQUEST.unpack(data)
    page_size=PAINT_PAGE if paint else PAGE
    if (magic!=(b'FH6GIQ02' if paint else b'FH6GIQ01') or not any(nonce) or cursor>LIMIT or cursor%page_size or
            (revision==UNKNOWN and cursor) or (revision!=UNKNOWN and revision>=2**63)):
        raise ValueError('Invalid garage page request')
    return nonce,None if revision==UNKNOWN else revision,cursor


def encode(session,nonce,page,paint=False):
    revision,cursor,total,status=(page[k] for k in ('revision','cursor','total','status'))
    cars=page['cars']
    page_size=PAINT_PAGE if paint else PAGE
    if (len(session)!=16 or not any(session) or len(nonce)!=16 or not any(nonce)
            or any(type(x) is not int for x in (revision,cursor,total,status))
            or not 0<=revision<2**63 or not 0<=cursor<=LIMIT or not 0<=total<=LIMIT
            or status not in (0,304,409,413,503) or len(cars)>page_size
            or (status and cars) or (status==0 and (cursor>total or len(cars)!=min(page_size,total-cursor)))):
        raise ValueError('Invalid garage page reply')
    rows=[];previous=''
    for car in cars:
        identifier=car['id'];model=car['model']
        if (type(identifier) is not str or len(identifier)!=32 or identifier<=previous
                or any(c not in '0123456789abcdef' for c in identifier)
                or not any(bytes.fromhex(identifier)) or type(model) is not int or not 0<model<2**32):
            raise ValueError('Invalid owned garage instance')
        if paint:
            kind,index=car.get('paint_kind',0),car.get('paint_index',0)
            if (type(kind) is not int or kind not in (0,1) or type(index) is not int
                    or not 0<=index<=65535 or kind==0 and index!=0):
                raise ValueError('Invalid owned car paint')
            rows.append(PAINT_CAR.pack(bytes.fromhex(identifier),model,kind,index))
        else:rows.append(CAR.pack(bytes.fromhex(identifier),model))
        previous=identifier
    return HEADER.pack(b'FH6GIV02' if paint else b'FH6GIV01',session,nonce,revision,cursor,total,len(rows),status)+b''.join(rows)
