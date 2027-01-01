"""Trusted local Autoshow catalogue manifests, never populated by player requests."""
import json
from pathlib import Path
import re

MAX_MODELS = 16384
MAX_MODEL = 1_000_000
MAX_PRICE = 999_999_999
MAX_MANIFEST_BYTES = 8 * 1024 * 1024


def validate_rows(rows):
    """Validate the entire batch before a caller opens a write transaction."""
    if type(rows) is not list or not 1 <= len(rows) <= MAX_MODELS:
        raise ValueError('Autoshow catalogue requires 1..16384 models')
    seen = set()
    result = []
    for row in rows:
        if type(row) is not dict or set(row) != {'model', 'price'}:
            raise ValueError('Autoshow model requires exactly model and price')
        model, price = row['model'], row['price']
        if type(model) is not int or not 1 <= model <= MAX_MODEL:
            raise ValueError('Invalid Autoshow model')
        if type(price) is not int or not 1 <= price <= MAX_PRICE:
            raise ValueError('Invalid Autoshow price')
        if model in seen:
            raise ValueError('Duplicate Autoshow model')
        seen.add(model)
        result.append({'model': model, 'price': price})
    return result


def validate_catalogue(document):
    if type(document) is not dict or set(document) != {'schema', 'game_sha256', 'source_kind', 'models'}:
        raise ValueError('Invalid Autoshow manifest fields')
    if type(document['schema']) is not int or document['schema'] != 1:
        raise ValueError('Unsupported Autoshow manifest schema')
    digest = document['game_sha256']
    if type(digest) is not str or re.fullmatch('[0-9a-f]{64}', digest) is None:
        raise ValueError('Invalid Autoshow game SHA256')
    if document['source_kind'] != 'native-autoshow':
        raise ValueError('Invalid Autoshow manifest source')
    return {'schema': 1, 'game_sha256': digest, 'source_kind': 'native-autoshow',
            'models': validate_rows(document['models'])}


def _unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('Duplicate Autoshow JSON field')
        result[key] = value
    return result


def _invalid_constant(value):
    raise ValueError(f'Invalid Autoshow JSON constant: {value}')


def load_catalogue(path):
    """Read a bounded local file; no URL, network fetch, or client upload path."""
    with Path(path).open('rb') as source:
        raw = source.read(MAX_MANIFEST_BYTES + 1)
    if len(raw) > MAX_MANIFEST_BYTES:
        raise ValueError('Autoshow manifest is too large')
    document = json.loads(raw.decode('utf-8'), object_pairs_hook=_unique_object,
                          parse_constant=_invalid_constant)
    return validate_catalogue(document)
