"""Session-enveloped owned-instance selection, no prices or native pointers.

An all-zero requested instance asks the server to select an owned copy of the
requested model. The returned instance is a real ledger ID, never a mint.
"""
import struct

REQUEST = struct.Struct('<8s16sQI16s')
REPLY = struct.Struct('<8s16s16sQQI16sII')
OK, NOT_OWNED, CONFLICT, UNAVAILABLE = 0, 403, 409, 503


def decode(data):
    if len(data) != REQUEST.size:
        raise ValueError('Invalid car selection size')
    magic, nonce, stream, model, instance = REQUEST.unpack(data)
    if magic != b'FH6CUQ01' or not any(nonce) or not stream or not model:
        raise ValueError('Invalid car selection')
    return nonce, stream, model, instance.hex() if any(instance) else None


def encode(session, nonce, stream, enforced, car=None, status=OK):
    if (len(session) != 16 or not any(session) or len(nonce) != 16 or not any(nonce)
            or not 0 < stream < 2**64 or type(enforced) is not bool
            or status not in (OK, NOT_OWNED, CONFLICT, UNAVAILABLE)):
        raise ValueError('Invalid car selection reply')
    revision, model, instance = 0, 0, bytes(16)
    if status == OK and enforced:
        if car is None:
            raise ValueError('Owned instance required')
        revision, model, instance = car['revision'], car['model'], bytes.fromhex(car['id'])
        if not 0 <= revision < 2**63 or not 0 < model < 2**32 or len(instance) != 16 or not any(instance):
            raise ValueError('Invalid owned instance')
    return REPLY.pack(b'FH6CUP01', session, nonce, stream, revision, model, instance, status, int(enforced))
