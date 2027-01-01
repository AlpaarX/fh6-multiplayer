"""Read-only account snapshots carried inside protocol-2 authenticated envelopes."""
import struct
from ..players import display_name

REQUEST = struct.Struct('<8s16s')
HEADER = struct.Struct('<8s16s16sQIIII32sH')


def request_nonce(payload):
    if len(payload) != REQUEST.size:
        raise ValueError('Invalid account request')
    magic, nonce = REQUEST.unpack(payload)
    if magic != b'FH6ACQ01' or not any(nonce):
        raise ValueError('Invalid account request')
    return nonce


def encode(session, nonce, state):
    name = display_name(state['display_name']).encode('utf-8')
    values = [state[k] for k in ('revision', 'credits', 'xp', 'level', 'xp_per_level')]
    if (len(session) != 16 or not any(session) or len(nonce) != 16 or not any(nonce) or
            any(type(v) is not int for v in values) or not 0 <= values[0] <= 2**63-1 or
            not 0 <= values[1] <= 999999999 or not 0 <= values[2] <= 2**31-1 or
            not 1 <= values[4] <= 2**31-1 or values[3] != 1+values[2]//values[4] or len(name)>192):
        raise ValueError('Invalid account projection')
    account = bytes.fromhex(state['account'])
    if len(account) != 32 or not any(account):
        raise ValueError('Invalid account identity')
    return HEADER.pack(b'FH6ACV01', session, nonce, *values, account, len(name))+name
