"""Provisioned player allowlist. Keys are never loaded from the public INI."""
from dataclasses import dataclass
import json
from pathlib import Path
import os
import re
import unicodedata


class PlayersError(ValueError):
    pass


@dataclass(frozen=True)
class Player:
    identity: bytes
    key: bytes
    enabled: bool
    display_name: str = ''


def display_name(value):
    """Host-approved plain text, safe for the game's markup-enabled labels."""
    if (type(value) is not str or not 1 <= len(value) <= 48 or value != value.strip() or
            any(unicodedata.category(c)[0] not in 'LNM' and c not in " ._-'" for c in value)):
        raise PlayersError('access.players_file: invalid display_name')
    return value


def _unique(items):
    result = {}
    for key, value in items:
        if key in result:
            raise PlayersError('access.players_file: duplicate JSON field')
        result[key] = value
    return result


def load_players(filename, environ=None):
    try:
        with Path(filename).open('rb') as stream:
            raw = stream.read(65537)
        if len(raw) > 65536:
            raise PlayersError('access.players_file: maximum 65536 bytes')
        value = json.loads(raw, object_pairs_hook=_unique)
    except (OSError, UnicodeError, ValueError, RecursionError) as error:
        raise PlayersError('access.players_file: cannot read valid player JSON') from error
    if type(value) is not dict or set(value) != {'schema', 'players'} or type(value['schema']) is not int or value['schema'] != 1 or type(value['players']) is not list or len(value['players']) > 256:
        raise PlayersError('access.players_file: expected schema 1 and at most 256 players')
    environment = os.environ if environ is None else environ
    players = {}
    key_names, enabled_keys = set(), set()
    for item in value['players']:
        required = {'identity', 'key_env', 'enabled'}
        if type(item) is not dict or not required <= set(item) <= required | {'display_name'}:
            raise PlayersError('access.players_file: player requires identity, key_env, enabled')
        identity, key_env, enabled = item['identity'], item['key_env'], item['enabled']
        if type(identity) is not str or not re.fullmatch('[a-fA-F0-9]{32}', identity) or not any(bytes.fromhex(identity)):
            raise PlayersError('access.players_file: identity must be nonzero 32-hex')
        if type(key_env) is not str or not re.fullmatch('[A-Za-z_][A-Za-z_0-9]{0,127}', key_env) or type(enabled) is not bool:
            raise PlayersError('access.players_file: invalid key_env or enabled')
        identity = bytes.fromhex(identity)
        if identity in players:
            raise PlayersError('access.players_file: duplicate player identity')
        if key_env in key_names:
            raise PlayersError('access.players_file: each player requires a distinct key_env')
        key_names.add(key_env)
        key = environment.get(key_env, '')
        if enabled and (not re.fullmatch('[a-fA-F0-9]{64}', key) or not any(bytes.fromhex(key))):
            raise PlayersError('access.players_file: enabled player key variable must contain nonzero 64-hex')
        decoded = bytes.fromhex(key) if enabled else b''
        if enabled and decoded in enabled_keys:
            raise PlayersError('access.players_file: enabled players require distinct keys')
        if enabled:
            enabled_keys.add(decoded)
        name = display_name(item['display_name']) if 'display_name' in item else 'Player ' + identity.hex()[:8]
        players[identity] = Player(identity, decoded, enabled, name)
    return players
