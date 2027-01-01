"""Read-only account presentation from provisioned gameplay identity and ledger.

The derived capability is separate from the gameplay PSK. Rotating a PSK does
not move progress: the account key depends on the provisioned identity only.
"""
from dataclasses import dataclass
import hashlib
import hmac
import re
import os
from pathlib import Path
import secrets
import tempfile

from ..players import load_players


def account_capability(identity, key, room_key):
    if (len(identity) != 16 or not any(identity) or len(key) != 32 or not any(key) or
            len(room_key) != 16 or not any(room_key)):
        raise ValueError('Invalid provisioned account credentials')
    return hmac.new(key, b'FH6/account-capability/v1\0' + room_key + identity,
                    hashlib.sha256).hexdigest()


def account_player_id(identity):
    if len(identity) != 16 or not any(identity):
        raise ValueError('Invalid provisioned account identity')
    return hashlib.sha256(b'FH6/server-account/v1\0' + identity).hexdigest()


def persistent_namespace(directory):
    """Transport room keys rotate; server progress must not rotate with them."""
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    path = directory/'account-server-id'
    if not path.exists():
        # Publish a complete file atomically. HTTP and UDP may initialize the
        # same store concurrently; no reader may observe a half-written ID.
        with tempfile.NamedTemporaryFile(dir=directory,prefix='.account-id-',delete=False) as stream:
            temporary=Path(stream.name)
            try:
                stream.write((secrets.token_hex(32)+'\n').encode('ascii'));stream.flush();os.fsync(stream.fileno())
                try:os.link(temporary,path)
                except FileExistsError:pass
            finally:temporary.unlink()
    with path.open('rb') as stream:
        value = stream.read(66)
    if not re.fullmatch(rb'[a-f0-9]{64}\n', value):
        raise ValueError('Invalid persistent account namespace')
    return value[:64].decode('ascii')


def project_account(account, state, xp_per_level=1000):
    return {**state, 'schema': 1, 'account': account.player,
            'display_name': account.display_name,
            'level': 1 + state['xp'] // xp_per_level, 'xp_per_level': xp_per_level}


@dataclass(frozen=True)
class AccountIdentity:
    player: str
    display_name: str


class AccountDirectory:
    def __init__(self, players_file, room_key, *, environ=None, xp_per_level=1000, namespace=None):
        self.players_file = players_file
        self.room_key = bytes.fromhex(room_key)
        if len(self.room_key) != 16 or not any(self.room_key):
            raise ValueError('Invalid account room')
        if type(xp_per_level) is not int or not 1 <= xp_per_level <= 2_147_483_647:
            raise ValueError('Invalid XP-per-level policy')
        self.xp_per_level = xp_per_level
        if namespace is not None and (type(namespace) is not str or not re.fullmatch('[a-f0-9]{64}', namespace)):
            raise ValueError('Invalid account namespace')
        self.namespace = namespace
        self.environ = environ
        load_players(players_file, environ)  # Refuse an invalid directory at startup.

    def authenticate(self, capability):
        if type(capability) is not str or not re.fullmatch('[a-f0-9]{64}', capability):
            return None
        # Reload the bounded allowlist so disable/key rotation takes effect on
        # the next request. A malformed directory fails closed, never to legacy.
        found = None
        for player in load_players(self.players_file, self.environ).values():
            if not player.enabled:
                continue
            expected = account_capability(player.identity, player.key, self.room_key)
            if hmac.compare_digest(expected, capability):
                found = AccountIdentity(account_player_id(player.identity), player.display_name)
        return found

    def project(self, account, state):
        return project_account(account, state, self.xp_per_level)
