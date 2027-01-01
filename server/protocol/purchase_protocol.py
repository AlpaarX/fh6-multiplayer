"""Bounded native purchase intents inside authenticated gameplay envelopes.

Clients send model/catalogue identifiers, never a price, balance or account.
The 128-bit buy request is a durable idempotency key, not a fresh retry nonce.
"""
import struct

QUOTE_REQUEST = struct.Struct('<8s16sI')
QUOTE_REPLY = struct.Struct('<8s16s16sIIIQQ32s')
BUY_REQUEST = struct.Struct('<8s16sQQI')
BUY_PAINT_REQUEST = struct.Struct('<8s16sQQIII')
BUY_REPLY = struct.Struct('<8s16s16sII16sQI')
OK, INVALID, FORBIDDEN, CONFLICT, UNAVAILABLE = 0, 400, 403, 409, 503
STATUSES = (OK, INVALID, FORBIDDEN, CONFLICT, UNAVAILABLE)
MAX_CREDITS = 999_999_999


def identity(value, size=16):
    return isinstance(value, bytes) and len(value) == size and any(value)


def integer(value, minimum, maximum):
    return type(value) is int and minimum <= value <= maximum


def decode_quote(payload):
    if len(payload) != QUOTE_REQUEST.size:
        raise ValueError('Invalid catalogue quote request size')
    magic, nonce, model = QUOTE_REQUEST.unpack(payload)
    if magic != b'FH6PCQ01' or not identity(nonce) or not model:
        raise ValueError('Invalid catalogue quote request')
    return nonce, model


def encode_quote(session, nonce, model, quote=None, status=OK, server_id=None):
    if (not identity(session) or not identity(nonce) or not integer(model, 1, 2**32-1)
            or type(status) is not int or status not in STATUSES):
        raise ValueError('Invalid catalogue quote reply')
    server_id = bytes(32) if server_id is None else server_id
    if (not isinstance(server_id, bytes) or len(server_id) != 32
            or (status != UNAVAILABLE and not identity(server_id, 32))):
        raise ValueError('Persistent purchase namespace required')
    price = version = revision = 0
    if status == OK:
        if not isinstance(quote, dict):
            raise ValueError('Catalogue quote required')
        price, version, revision = (quote[key] for key in ('price', 'catalog_version', 'revision'))
        if (not integer(price, 1, MAX_CREDITS) or not integer(version, 1, 2**63-1)
                or not integer(revision, 0, 2**63-2)):
            raise ValueError('Invalid catalogue quote values')
    return QUOTE_REPLY.pack(b'FH6PCV01', session, nonce, status, model, price, version, revision, server_id)


def decode_buy(payload):
    if len(payload) != BUY_REQUEST.size:
        raise ValueError('Invalid purchase intent size')
    magic, request, revision, catalog_version, model = BUY_REQUEST.unpack(payload)
    if (magic != b'FH6PBQ01' or not identity(request) or not model
            or revision > 2**63-2 or not 1 <= catalog_version <= 2**63-1):
        raise ValueError('Invalid purchase intent')
    return request, revision, catalog_version, model


def decode_buy_paint(payload):
    if len(payload) != BUY_PAINT_REQUEST.size:
        raise ValueError('Invalid painted purchase intent size')
    magic, request, revision, catalog_version, model, kind, index = BUY_PAINT_REQUEST.unpack(payload)
    if (magic != b'FH6PBQ02' or not identity(request) or not model
            or revision > 2**63-2 or not 1 <= catalog_version <= 2**63-1
            or kind not in (0, 1) or not 0 <= index <= 65535 or kind == 0 and index != 0):
        raise ValueError('Invalid painted purchase intent')
    return request, revision, catalog_version, model, kind, index


def encode_buy(session, request, model, receipt=None, status=OK):
    if (not identity(session) or not identity(request) or not integer(model, 1, 2**32-1)
            or type(status) is not int or status not in STATUSES):
        raise ValueError('Invalid purchase receipt')
    instance, revision, credits = bytes(16), 0, 0
    if status == OK:
        if not isinstance(receipt, dict):
            raise ValueError('Committed purchase receipt required')
        revision, credits = receipt['revision'], receipt['credits']
        instance = bytes.fromhex(receipt['instance'])
        if (not identity(instance) or not integer(revision, 1, 2**63-1)
                or not integer(credits, 0, MAX_CREDITS)):
            raise ValueError('Invalid committed purchase values')
    return BUY_REPLY.pack(b'FH6PBV01', session, request, status, model, instance, revision, credits)
