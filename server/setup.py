"""Create an authenticated two-player configuration in a new private directory."""
import argparse
import configparser
import ipaddress
import json
import math
import os
from pathlib import Path
import re
import secrets
import sys
import unicodedata

from .config import load_config
from .local_host import windows_private_acl


class SetupError(ValueError):
    pass


def endpoint(value):
    if type(value) is not str or not 1 <= len(value) <= 63:
        raise SetupError('address: use an ASCII IPv4 address or hostname of at most 63 characters')
    try:
        address = ipaddress.IPv4Address(value)
    except ipaddress.AddressValueError:
        if (re.fullmatch(r'[0-9.]+', value) or
                not all(re.fullmatch(r'[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?', label)
                        for label in value.split('.'))):
            raise SetupError('address: use an ASCII IPv4 address or hostname of at most 63 characters')
    else:
        if address.is_unspecified or address.is_multicast or str(address) == '255.255.255.255':
            raise SetupError('address: select the reachable server address, not a bind wildcard')
    return value


def private_directory(path):
    # Exclusive creation never modifies an existing directory, its ACL or its data.
    path.mkdir(mode=0o700)
    if os.name == 'nt':
        windows_private_acl(path, secure=True)


def private_file(path, content):
    fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
    with os.fdopen(fd, 'w', encoding='utf-8', newline='\n') as stream:
        stream.write(content)
    if os.name == 'nt':
        windows_private_acl(path, secure=True)


def random_value(size, used):
    for _ in range(64):
        value = secrets.token_bytes(size)
        if len(value) == size and any(value) and value not in used:
            used.add(value)
            return value.hex()
    raise SetupError('random: could not generate distinct nonzero credentials')


def create_instance(destination, *, name='FH6 Private Server', bind='127.0.0.1',
                    address='127.0.0.1', port=20067, disable_ai=False, spawn=None):
    address = endpoint(address)
    try:
        bind = str(ipaddress.IPv4Address(bind))
    except (ValueError, TypeError):
        raise SetupError('bind: expected an IPv4 address') from None
    if type(port) is not int or not 1 <= port <= 65535:
        raise SetupError('port: expected an integer from 1 to 65535')
    if (type(name) is not str or not name or name.strip() != name or len(name.encode('utf-8')) > 96 or
            any(unicodedata.category(c).startswith('C') or c in '\u2028\u2029' for c in name)):
        raise SetupError('name: use 1..96 UTF-8 bytes without controls or edge whitespace')
    if type(disable_ai) is not bool:
        raise SetupError('disable_ai: expected a boolean')
    if spawn is not None:
        if (type(spawn) not in (tuple, list) or len(spawn) != 4 or
                any(type(v) not in (int, float) or not math.isfinite(v) for v in spawn) or
                any(abs(v) > 1000000 for v in spawn[:3]) or spawn[1] <= -1000 or abs(spawn[3]) > math.pi):
            raise SetupError('spawn: expected bounded x y z heading_radians')
    destination = Path(destination).expanduser().absolute()
    private_directory(destination)
    # All failures retain this private partial directory for owner inspection.
    private_file(destination/'.gitignore', '*\n')
    used = set()
    identities = [random_value(16, used) for _ in range(2)]
    keys = [random_value(32, used) for _ in range(2)]
    environment = {f'FH6_PLAYER_{i+1}_KEY': key for i, key in enumerate(keys)}
    players = [{'identity': identity, 'key_env': f'FH6_PLAYER_{i+1}_KEY', 'enabled': True}
               for i, identity in enumerate(identities)]
    private_file(destination/'players.private.json', json.dumps({'schema': 1, 'players': players}, indent=2)+'\n')
    private_file(destination/'server.secrets.json', json.dumps({'schema': 1, 'environment': environment}, indent=2)+'\n')
    parser = configparser.ConfigParser(interpolation=None)
    parser['server'] = dict(schema='2', name=name, bind=bind, public_address=address,
                            port=str(port), capacity='2', timeout_seconds='3', status_enabled='true')
    parser['access'] = dict(mode='authenticated', players_file='players.private.json')
    parser['world'] = dict(disable_ai='true' if disable_ai else 'false',
                           spawn='' if spawn is None else ','.join(str(v) for v in spawn))
    parser['storage'] = dict(state_directory='data')
    parser['logging'] = dict(level='info')
    import io
    text = io.StringIO()
    parser.write(text)
    private_file(destination/'server.private.ini', text.getvalue())
    for index, (identity, key) in enumerate(zip(identities, keys), 1):
        directory = destination/f'player-{index}'
        private_directory(directory)
        private_file(directory/'server-auth.ini',
                     f'[authentication]\nserver={address}\nport={port}\nidentity={identity}\nkey={key}\n')
    # Existing production parser validates all emitted settings without global env changes.
    load_config(destination/'server.private.ini', environ=environment)
    private_file(destination/'README.txt', '''PRIVATE AUTHENTICATED SERVER INSTANCE

1. Select server.private.ini and server.secrets.json in the launcher's Local server menu.
   Check before Start. The standalone server can also use server/local_host.py:
   python3 -m server.local_host check --config /absolute/path/server.private.ini --secrets-file /absolute/path/server.secrets.json --state-dir /absolute/path/private-control-state
   Replace check with start to launch, and use status/stop with the same state-dir.
2. Give each player ONLY their own player-1/server-auth.ini or player-2/server-auth.ini
   through a private channel. They place it beside launcher.ini and select
   Authenticated. Never give out server.secrets.json or the other player's file.
3. The selected launcher server address and UDP port must exactly match credentials.
   Defaults are loopback-only. For another computer use explicit --bind/--address
   during setup, then configure the owner's firewall/NAT separately if required.
4. Keep this entire instance private; never share it as a download or diagnostic.
   Check Windows permissions locally; Windows ACL behavior remains runtime-unverified.
5. No game/server/service was started. Xbox startup is unchanged; native server
   profile/economy switching is unfinished. Capacity is two players.
''')
    return dict(event='server_setup_created', schema=2, players=2,
                server_started=False, credentials_printed=False)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path, help='NEW private directory; parent must exist')
    parser.add_argument('--name', default='FH6 Private Server')
    parser.add_argument('--bind', default='127.0.0.1', help='listen IPv4; default is loopback only')
    parser.add_argument('--address', default='127.0.0.1', help='exact IPv4/ASCII hostname players select')
    parser.add_argument('--port', type=int, default=20067)
    parser.add_argument('--disable-ai', action='store_true')
    parser.add_argument('--spawn', nargs=4, type=float, metavar=('X', 'Y', 'Z', 'HEADING'))
    args = parser.parse_args(argv)
    try:
        result = create_instance(args.destination, name=args.name, bind=args.bind,
                                 address=args.address, port=args.port,
                                 disable_ai=args.disable_ai, spawn=args.spawn)
    except SetupError as error:
        print(json.dumps({'error': 'server_setup_refused', 'message': str(error)}), file=sys.stderr)
        return 2
    except (OSError, ValueError):
        print(json.dumps({'error': 'server_setup_refused',
                          'message': 'Use a new private writable directory with an existing parent. Retain any partial output; existing data was not replaced.'}), file=sys.stderr)
        return 2
    print(json.dumps(result, sort_keys=True))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
