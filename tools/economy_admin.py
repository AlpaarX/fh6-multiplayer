#!/usr/bin/env python3
"""Local host administration; no admin credential or minting API is sent to players."""
import argparse
import hashlib
import json
from pathlib import Path
import secrets
import sqlite3
from economy_store import EconomyStore
from server.config import load_config
from server.services.accounts import persistent_namespace,account_player_id
from server.services.catalogue import load_catalogue

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', type=Path, default=ROOT / 'lan-room.json')
    parser.add_argument('--db', type=Path, default=ROOT / 'launcher-state/profiles.sqlite3')
    parser.add_argument('--server-config',type=Path,help='authenticated server INI; uses its persistent state directory')
    parser.add_argument('--identity',action='store_true',help='player argument is a provisioned 32-hex identity')
    commands = parser.add_subparsers(dest='command', required=True)
    show = commands.add_parser('show')
    show.add_argument('player', help='64-hex server player ID, never an Xbox ID or shared room key')
    commands.add_parser('players')
    catalog = commands.add_parser('catalog')
    catalog.add_argument('model', type=int)
    catalog.add_argument('price', type=int)
    catalog.add_argument('--disable', action='store_true')
    bulk = commands.add_parser('import-autoshow', help='import a trusted local native Autoshow manifest')
    bulk.add_argument('manifest', type=Path)
    reward = commands.add_parser('reward')
    reward.add_argument('player')
    reward.add_argument('--credits', type=int, default=0)
    reward.add_argument('--xp', type=int, default=0)
    reward.add_argument('--model', type=int)
    reward.add_argument('--reward-id', default=None, help='reuse the same 32-hex ID for a retry; never grant twice')
    args = parser.parse_args()
    try:
        manifest = load_catalogue(args.manifest) if args.command == 'import-autoshow' else None
        if args.server_config:
            config=load_config(args.server_config)
            if config.mode!='authenticated':raise ValueError('Authenticated server configuration required')
            args.db=config.state_directory/'profiles.sqlite3';room=persistent_namespace(config.state_directory)
        else:
            room_key = json.loads(args.config.read_text())['room']
            room = hashlib.sha256(bytes.fromhex(room_key)).hexdigest()
            if len(bytes.fromhex(room_key)) != 16:raise ValueError('Invalid room key')
        if args.identity:
            if not args.server_config or args.command not in ('show','reward'):
                raise ValueError('--identity requires --server-config and show/reward')
            value=bytes.fromhex(args.player)
            from server.players import load_players
            player=load_players(config.players_file).get(value)
            if player is None or not player.enabled:raise ValueError('Enabled provisioned identity required')
            args.player=account_player_id(value)
        args.db.parent.mkdir(parents=True, exist_ok=True)
        store = EconomyStore(args.db)
        args.db.chmod(0o600)
        if args.command == 'show':
            result = store.load(room, args.player)
        elif args.command == 'players':
            with store.connect() as db:
                result = [row[0] for row in db.execute('SELECT player FROM economy_accounts WHERE room=? ORDER BY player', (room,))]
        elif args.command == 'import-autoshow':
            result = store.import_catalog(room, manifest['models'])
            result.update(game_sha256=manifest['game_sha256'], source_kind=manifest['source_kind'])
        elif args.command == 'catalog':
            result = {'version': store.set_catalog(room, args.model, args.price, not args.disable)}
        else:
            result = {'reward': store.issue_reward(room, args.player, args.reward_id or secrets.token_hex(16),
                                                  args.credits, args.xp, args.model)}
        print(json.dumps(result, indent=2))
    except (OSError, ValueError, KeyError, sqlite3.Error) as error:
        parser.exit(1, f'Economy: {error}\n')


if __name__ == '__main__':
    main()
