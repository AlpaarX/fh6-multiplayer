"""Strict version-one server settings; secrets are supplied through the environment."""
from dataclasses import dataclass
from pathlib import Path
import configparser
import ipaddress
import math
import os
import re
import unicodedata
import secrets
from .players import load_players, PlayersError


class ConfigError(ValueError):
    pass


@dataclass(frozen=True)
class Config:
    path: Path
    name: str
    bind: str
    public_address: str
    port: int
    capacity: int
    timeout_seconds: float
    room_key: bytes
    disable_ai: bool
    spawn: tuple | None
    state_directory: Path
    log_level: str
    status_enabled: bool
    schema: int = 1
    mode: str = "legacy"
    players_file: Path | None = None
    account_xp_per_level: int = 1000
    enforce_owned_cars: bool = False
    catalogue: str = "autoshow"


SCHEMA = {
    'server': {'schema', 'name', 'bind', 'public_address', 'port', 'capacity',
               'timeout_seconds', 'status_enabled'},
    'access': {'room_key_env', 'mode', 'players_file'},
    'world': {'disable_ai', 'spawn'},
    'storage': {'state_directory'},
    'logging': {'level'},
    'economy': {'xp_per_level', 'enforce_owned_cars', 'catalogue'},
}


def load_config(filename, *, bind=None, port=None, environ=None):
    path = Path(filename).resolve()
    parser = configparser.ConfigParser(interpolation=None, strict=True)
    parser.optionxform = str
    try:
        with path.open(encoding='utf-8') as stream:
            parser.read_file(stream)
    except (OSError, UnicodeError, configparser.Error) as error:
        raise ConfigError('config: cannot read valid INI configuration') from error
    if parser.defaults():
        raise ConfigError('DEFAULT: inherited settings are not supported')
    for section in parser.sections():
        if section not in SCHEMA:
            raise ConfigError(f'{section}: unknown section')
        for key in parser[section]:
            if key not in SCHEMA[section]:
                raise ConfigError(f'{section}.{key}: unknown setting')

    def get(section, key, fallback=None):
        value = parser.get(section, key, fallback=fallback)
        if value is None:
            raise ConfigError(f'{section}.{key}: required setting')
        return value

    def integer(section, key, fallback, low, high):
        raw = get(section, key, str(fallback))
        if len(raw) > 10 or not re.fullmatch('[0-9]+', raw):
            raise ConfigError(f'{section}.{key}: expected an integer')
        value = int(raw)
        if not low <= value <= high:
            raise ConfigError(f'{section}.{key}: expected {low}..{high}')
        return value

    def boolean(section, key, fallback):
        raw = get(section, key, fallback)
        if raw not in ('true', 'false'):
            raise ConfigError(f'{section}.{key}: expected true or false')
        return raw == 'true'

    schema = integer('server', 'schema', 0, 1, 2)
    mode = get('access', 'mode', 'legacy' if schema == 1 else '')
    if (schema == 1 and mode != 'legacy') or (schema == 2 and mode != 'authenticated'):
        raise ConfigError('access.mode: schema 1 requires legacy; schema 2 requires authenticated')
    if schema == 1 and parser.has_option('access', 'players_file'):
        raise ConfigError('access.players_file: requires schema 2')
    if schema == 2 and parser.has_option('access', 'room_key_env'):
        raise ConfigError('access.room_key_env: unavailable in authenticated mode')
    name = get('server', 'name', 'FH6 Private Server')
    if not name or len(name.encode('utf-8')) > 96 or any(unicodedata.category(c).startswith('C') or c in '\u2028\u2029' for c in name):
        raise ConfigError('server.name: expected 1..96 UTF-8 bytes without controls')
    address = bind if bind is not None else get('server', 'bind', '127.0.0.1')
    try:
        ipaddress.IPv4Address(address)
    except (ValueError, TypeError) as error:
        raise ConfigError('server.bind: expected an IPv4 address') from error
    selected_port = integer('server', 'port', 20067, 1, 65535)
    if port is not None:
        if type(port) is not int or not 1 <= port <= 65535:
            raise ConfigError('server.port: expected 1..65535')
        selected_port = port
    public = get('server', 'public_address', '')
    if len(public) > 253 or (public and not re.fullmatch(r'[A-Za-z0-9.:-]+', public)):
        raise ConfigError('server.public_address: expected a hostname or IP address')
    capacity = integer('server', 'capacity', 2, 2, 2)
    try:
        timeout = float(get('server', 'timeout_seconds', '3'))
    except ValueError as error:
        raise ConfigError('server.timeout_seconds: expected 1..30 seconds') from error
    if not math.isfinite(timeout) or not 1 <= timeout <= 30:
        raise ConfigError('server.timeout_seconds: expected 1..30 seconds')
    players_file = None
    if schema == 1:
        env_name = get('access', 'room_key_env', 'FH6MP_ROOM_KEY')
        if not re.fullmatch(r'[A-Za-z_][A-Za-z_0-9]{0,127}', env_name):
            raise ConfigError('access.room_key_env: expected an environment variable name')
        secret = (os.environ if environ is None else environ).get(env_name, '')
        if not re.fullmatch('[a-fA-F0-9]{32}', secret):
            raise ConfigError('access.room_key_env: referenced variable must contain 32 hexadecimal digits')
        room_key = bytes.fromhex(secret)
    else:
        if timeout != 3:
            raise ConfigError('server.timeout_seconds: authenticated mode requires 3 seconds')
        players_file = Path(get('access', 'players_file'))
        if not players_file.is_absolute():
            players_file = path.parent / players_file
        players_file = players_file.resolve()
        try:
            load_players(players_file, environ)
        except PlayersError as error:
            raise ConfigError(str(error)) from error
        room_key = secrets.token_bytes(16)
    raw_spawn = get('world', 'spawn', '').strip()
    spawn = None
    if raw_spawn:
        try:
            values = tuple(float(value.strip()) for value in raw_spawn.split(','))
        except ValueError as error:
            raise ConfigError('world.spawn: expected x,y,z,heading_radians') from error
        if len(values) != 4 or not all(math.isfinite(v) for v in values) or any(abs(v) > 1000000 for v in values[:3]) or values[1] <= -1000 or abs(values[3]) > math.pi:
            raise ConfigError('world.spawn: expected bounded x,y,z,heading_radians')
        spawn = values
    state = Path(get('storage', 'state_directory', 'data'))
    if not state.is_absolute():
        state = path.parent / state
    level = get('logging', 'level', 'info')
    if level not in ('info', 'warning', 'error'):
        raise ConfigError('logging.level: expected info, warning, or error')
    owned_cars = boolean('economy', 'enforce_owned_cars', 'false')
    if owned_cars and mode != 'authenticated':
        raise ConfigError('economy.enforce_owned_cars: requires authenticated mode')
    catalogue = get('economy', 'catalogue', 'autoshow')
    if catalogue not in ('autoshow', 'manual'):
        raise ConfigError('economy.catalogue: expected autoshow or manual')
    return Config(path, name, str(address), public, selected_port, capacity, timeout,
                  room_key, boolean('world', 'disable_ai', 'false'),
                  spawn, state.resolve(), level,
                  boolean('server', 'status_enabled', 'true'), schema, mode, players_file,
                  integer('economy', 'xp_per_level', 1000, 1, 2_147_483_647), owned_cars, catalogue)
