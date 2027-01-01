#!/usr/bin/env python3
"""Player economy client. Credentials stay in the existing private profile INI."""
import argparse
import configparser
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import sys
from urllib.error import HTTPError, URLError
from urllib.parse import urlsplit
from urllib.request import Request, HTTPRedirectHandler, build_opener

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))
from server.services.accounts import account_capability, account_player_id


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, request, response, code, message, headers, new_url):
        return None  # Never forward the private player capability elsewhere.


class EconomyClient:
    def __init__(self, config, pending, *, endpoint=None, room=None):
        raw = Path(config).read_bytes()
        settings = configparser.ConfigParser(interpolation=None)
        settings.read_string(raw.decode('utf-16' if raw.startswith((b'\xff\xfe', b'\xfe\xff')) else 'utf-8-sig'))
        if settings.has_section('authentication'):
            auth = settings['authentication']
            if endpoint is None or room is None:
                raise ValueError('Provisioned account requires endpoint and room')
            identity, key = bytes.fromhex(auth['identity']), bytes.fromhex(auth['key'])
            token = account_capability(identity, key, bytes.fromhex(room))
            self.account_id = account_player_id(identity)
        else:
            profile = settings['profile']
            endpoint, token, room = profile['endpoint'], profile['token'], profile['room']
            self.account_id = None
        parts = urlsplit(endpoint)
        if (parts.scheme not in ('http', 'https') or not parts.hostname or parts.username or parts.password or
                parts.path != '/v1/profile' or parts.query or parts.fragment):
            raise ValueError('Invalid profile endpoint')
        if not re.fullmatch('[0-9a-f]{64}', token) or not re.fullmatch('[0-9a-f]{32}', room):
            raise ValueError('Invalid private profile identity')
        self.base = endpoint[:-len('/profile')] + '/economy'
        self.headers = {'Authorization': 'Bearer ' + token, 'X-Room-Key': room, 'Content-Type': 'application/json'}
        stable = self.account_id or token
        self.identity = hashlib.sha256((self.base + room + stable).encode()).hexdigest()
        self.pending = Path(pending)
        self.opener = build_opener(NoRedirect())

    def request(self, method, route='', body=None, *, account=False):
        raw = None if body is None else json.dumps(body).encode()
        url = self.base[:-len('/economy')] + '/account' if account else self.base + route
        request = Request(url, data=raw, headers=self.headers, method=method)
        with self.opener.open(request, timeout=20) as response:
            data = response.read(4 * 1024 * 1024 + 1)
            if len(data) > 4 * 1024 * 1024:
                raise ValueError('Economy response exceeds limit')
            result = json.loads(data)
            if account and (self.account_id is None or result.get('account') != self.account_id):
                raise ValueError('Account response identity mismatch')
            return result

    def transact(self, operation, **values):
        if self.pending.exists():
            raise ValueError('A transaction is pending; use retry before starting another')
        state = self.request('GET')
        body = {'request': secrets.token_hex(16), 'revision': state['revision'], **values}
        pending = {'identity': self.identity, 'operation': operation, 'body': body}
        self.pending.parent.mkdir(parents=True, exist_ok=True)
        fd = os.open(self.pending, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, 'w') as output:
            json.dump(pending, output)
            output.flush()
            os.fsync(output.fileno())
        return self.retry()

    def retry(self):
        if self.pending.stat().st_size > 16384:
            raise ValueError('Invalid pending transaction')
        pending = json.loads(self.pending.read_text())
        if pending.get('identity') != self.identity or pending.get('operation') not in ('buy', 'claim'):
            raise ValueError('Pending transaction belongs to another server/player or has an invalid operation')
        try:
            result = self.request('POST', '/' + pending['operation'], pending['body'])
        except HTTPError as error:
            # These are definitive rejections. Transport/5xx failures keep the
            # original ID/body, including when the committed response was lost.
            if error.code in (400, 403, 409):
                self.pending.unlink()
            raise
        self.pending.unlink()
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', type=Path, default=ROOT.parent/'Forza Horizon 6/game/fh6-server-profile.ini')
    parser.add_argument('--pending', type=Path, default=ROOT / 'launcher-state/economy-pending.json')
    parser.add_argument('--endpoint', help='account service endpoint ending /v1/profile for provisioned credentials')
    parser.add_argument('--room', help='32-hex room key for provisioned credentials')
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('balance')
    commands.add_parser('account')
    commands.add_parser('catalog')
    commands.add_parser('retry')
    claim = commands.add_parser('claim')
    claim.add_argument('reward')
    buy = commands.add_parser('buy')
    buy.add_argument('model', type=int)
    buy.add_argument('catalog_version', type=int)
    args = parser.parse_args()
    try:
        client = EconomyClient(args.config, args.pending, endpoint=args.endpoint, room=args.room)
        if args.command == 'account':
            result = client.request('GET', account=True)
        elif args.command == 'balance':
            result = client.request('GET')
        elif args.command == 'catalog':
            result = client.request('GET', '/catalog')
        elif args.command == 'retry':
            result = client.retry()
        elif args.command == 'buy':
            result = client.transact('buy', model=args.model, catalog_version=args.catalog_version)
        else:
            result = client.transact('claim', reward=args.reward)
        print(json.dumps(result, indent=2))
    except HTTPError as error:
        if error.code not in (400, 403, 409):
            parser.exit(1, f'Economy request unresolved (HTTP {error.code}). Keep any pending file and use retry after resolving the server error.\n')
        parser.exit(1, f'Economy request declined (HTTP {error.code}). Reload balance/catalogue before a new request.\n')
    except (OSError, ValueError, KeyError, URLError) as error:
        parser.exit(1, f'Economy: {error}. If a transaction is pending, use retry.\n')


if __name__ == '__main__':
    main()
