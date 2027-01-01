#!/usr/bin/env python3
"""Open an unpublished account preview with private loopback server/settings.

Connect and Disconnect remain user actions. No game inputs or published files
are changed. Closing the preview cooperatively cleans up its helper and server.
"""
import argparse
import configparser
import hashlib
import json
import os
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import run_launcher
from server import local_host
from server.services.accounts import account_player_id, persistent_namespace
from server.services.economy import EconomyStore

STATE = ROOT/'launcher-state-account-preview'
UNIT = 'fh6-account-preview'


def private(path, value):
    with path.open('x', encoding='utf-8') as stream:
        os.chmod(path, 0o600)
        stream.write(value)


def windows(path):
    return 'Z:'+str(path.resolve()).replace('/', '\\')


def stage():
    blobs = [(ROOT/'build'/name).read_bytes()
             for name in ('launcher-ui.exe', 'fh6-client.exe')]
    hashes = [hashlib.sha256(blob).hexdigest() for blob in blobs]
    version = hashlib.sha256(('FH6MP-release-1\n'+'\n'.join(hashes)).encode()).hexdigest()
    folder = ROOT/'build/launcher-runs'/('account-preview-'+version[:16])
    folder.mkdir(parents=True, exist_ok=True)
    for name, blob in zip(('ForzaMultiplayer.exe', 'fh6-client.exe'), blobs):
        path = folder/name
        if path.exists():
            if path.read_bytes() != blob:
                raise ValueError('Preview binary integrity mismatch')
        else:
            path.write_bytes(blob)
    return folder, version


def provision():
    local_host.private_directory(STATE)
    auth = STATE/'server-auth.ini'
    if not auth.exists():
        # Bind once to find an available loopback port. The server subsequently
        # binds this port or refuses; it never takes over another process.
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            probe.bind(('127.0.0.1', 0))
            port = probe.getsockname()[1]
        identity, key = secrets.token_hex(16), secrets.token_hex(32)
        private(STATE/'server.secrets.json', json.dumps({'schema': 1, 'environment': {'FH6_ACCOUNT_PREVIEW_KEY': key}}))
        private(STATE/'players.json', json.dumps({'schema': 1, 'players': [
            {'identity': identity, 'key_env': 'FH6_ACCOUNT_PREVIEW_KEY',
             'enabled': True, 'display_name': 'Server Preview'}]}))
        private(STATE/'server.ini', f'''[server]
schema=2
name=Local Account Preview
bind=127.0.0.1
port={port}
capacity=2
timeout_seconds=3
status_enabled=true
[access]
mode=authenticated
players_file=players.json
[world]
disable_ai=false
[storage]
state_directory=data
[logging]
level=error
[economy]
xp_per_level=1000
enforce_owned_cars=true
''')
        # Publish the client credentials last: partial setup never looks ready.
        private(auth, f'[authentication]\nserver=127.0.0.1\nport={port}\nidentity={identity}\nkey={key}\n')
    credentials = configparser.ConfigParser(interpolation=None)
    credentials.read(auth)
    identity = bytes.fromhex(credentials['authentication']['identity'])
    port = int(credentials['authentication']['port'])
    # This private preview now exercises the ownership boundary. An existing
    # server reads the new policy only on its next cooperative restart.
    server_config=STATE/'server.ini'
    settings=configparser.ConfigParser(interpolation=None)
    settings.read(server_config)
    settings['economy']['enforce_owned_cars']='true'
    with server_config.open('w',encoding='utf-8') as stream:
        settings.write(stream)
    data = local_host.private_directory(STATE/'data')
    namespace = persistent_namespace(data)
    store = EconomyStore(data/'profiles.sqlite3')
    (data/'profiles.sqlite3').chmod(0o600)
    player = account_player_id(identity)
    store.issue_reward(namespace, player, '11'*16, 123456, 2200)
    store.transact(namespace, player, 'claim', {'request': '22'*16, 'revision': 0, 'reward': '11'*16})
    config = STATE/'launcher.ini'
    if not config.exists():
        private(config, f'''[launcher]
server=127.0.0.1
port={port}
name=Server Preview
game={windows(ROOT.parent/'Forza Horizon 6/game/forzahorizon6.exe')}
client_mode=authenticated
auth_file={windows(auth)}
''')
    return config


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--foreground', action='store_true')
    parser.add_argument('--garage-ui', action='store_true',
                        help='Explicitly opt in to the experimental native garage adapter; disabled by default')
    parser.add_argument('--purchase-ui', action='store_true',
                        help='Explicitly opt in to native server-purchase routing')
    parser.add_argument('--startup-research', action='store_true',
                        help='Opt in this private launcher to the current native startup trial')
    parser.add_argument('--startup-flow', action='store_true',
                        help='Explicitly opt in to the separate native startup-flow research trial')
    args = parser.parse_args()
    if args.startup_flow:
        args.startup_research=True
        os.environ['FH6MP_STARTUP_FLOW']='1'
    else:
        os.environ.pop('FH6MP_STARTUP_FLOW',None)
    if args.startup_research:
        os.environ['FH6MP_STARTUP_RESEARCH']='native-intro-research-20261107'
    else:
        os.environ.pop('FH6MP_STARTUP_RESEARCH',None)
    if not args.foreground:
        if subprocess.run(['systemctl', '--user', 'is-active', '--quiet', UNIT]).returncode == 0:
            # Its mode and binary identity may predate this requested trial.
            # Never silently activate a stale or differently gated instance.
            parser.exit(2, 'An account preview is already running. Close its window normally and wait for '
                        'helper cleanup, then rerun this command with the desired --garage-ui option.\n')
        command = ['systemd-run', '--user', '--collect', '--unit='+UNIT,
                   '--working-directory='+str(ROOT)]
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'XDG_RUNTIME_DIR', 'DBUS_SESSION_BUS_ADDRESS'):
            if key in os.environ:
                command.append('--setenv='+key+'='+os.environ[key])
        arguments = ['--foreground']
        if args.garage_ui:
            arguments.append('--garage-ui')
        if args.purchase_ui:
            arguments.append('--purchase-ui')
        if args.startup_research:
            arguments.append('--startup-research')
        if args.startup_flow:
            arguments.append('--startup-flow')
        return subprocess.run([*command, sys.executable, str(Path(__file__).resolve()), *arguments]).returncode
    config = provision()
    folder, version = stage()
    controller = local_host.private_directory(STATE/'local-server')
    result = local_host.start(STATE/'server.ini', controller, STATE/'server.secrets.json', 'systemd')
    if result['state'] != 'running':
        raise RuntimeError('Preview server did not start: '+result['code'])
    logs = local_host.private_directory(STATE/'logs')
    env = {**os.environ, 'STEAM_COMPAT_CLIENT_INSTALL_PATH': str(Path.home()/'.local/share/Steam'),
           'STEAM_COMPAT_DATA_PATH': str(run_launcher.DEFAULT_PREFIX),
           'PROTON_USE_XALIA': '0', 'WINEDEBUG': '-all',
           'FH6MP_LOCAL_PREVIEW': '1', 'FH6MP_ACCOUNT_UI': '1',
           'FH6MP_CONFIG_PATH': windows(config), 'FH6MP_LOG_PATH': windows(logs),
           'FH6MP_GAME_REQUEST': windows(STATE/'start-game.request'), 'FH6MP_RELEASE': version}
    # Do not inherit production updater/control paths into the local preview.
    for name in ('FH6MP_RELOAD_REQUEST', 'FH6MP_UPDATER_PATH', 'FH6MP_UPDATE_RESULT',
                 'FH6MP_LOCAL_SERVER_BRIDGE', 'FH6MP_LOCAL_SERVER_RESULT', 'FH6MP_GARAGE_UI', 'FH6MP_PURCHASE_UI'):
        env.pop(name, None)
    if args.garage_ui:
        env['FH6MP_GARAGE_UI'] = '1'
    if args.purchase_ui:
        env['FH6MP_PURCHASE_UI'] = '1'
    command = [str(run_launcher.DEFAULT_PROTON), 'runinprefix', str(folder/'ForzaMultiplayer.exe')]
    print(json.dumps({'preview': version[:12], 'account': 'Server Preview', 'level': 3, 'credits': 123456,
                      'garage_ui': args.garage_ui}), flush=True)
    try:
        request=STATE/'start-game.request';request.unlink(missing_ok=True)
        resume_background=False
        while True:
            gui_command=[*command,'--background'] if resume_background else command
            child = subprocess.Popen(gui_command, env=env, cwd=folder)
            resume_background=False
            start = time.monotonic();seen = False;handoff=False;explicit=False;launched_after=0.
            while True:
                gui=any(run_launcher.owned_images('ForzaMultiplayer.exe',folder))
                seen=seen or gui
                if not gui and (seen or time.monotonic()-start>30):break
                show=STATE/'show-preview.request'
                if gui and show.exists():
                    show.unlink();subprocess.run([*command,'--activate'],env=env,cwd=folder,timeout=10)
                explicit=request.exists()
                if run_launcher.handoff_allowed(gui,any(run_launcher.owned_helpers(folder)),
                        run_launcher.game_alive(run_launcher.DEFAULT_PREFIX),explicit,
                        run_launcher.steam_launch_pending(run_launcher.DEFAULT_PREFIX)):
                    (STATE/'game-launch.pending').touch()
                    result=subprocess.run([*command,'--yield-for-game'],env=env,cwd=folder,timeout=10)
                    if result.returncode==0:
                        request.unlink(missing_ok=True)
                        if explicit:
                            launched_after=time.time()
                            subprocess.Popen(['steam',run_launcher.GAME_URI],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
                        handoff=True;break
                    (STATE/'game-launch.pending').unlink(missing_ok=True)
                time.sleep(.2)
            while any(run_launcher.owned_helpers(folder)):time.sleep(.5)
            if handoff:
                if run_launcher.await_game(run_launcher.DEFAULT_PREFIX,STATE):
                    if explicit:
                        run_launcher.launcher_startup(folder,run_launcher.DEFAULT_PROTON,
                            run_launcher.DEFAULT_PREFIX,STATE,launched_after)
                    resume_background=True
                    continue
                break
            if not seen:raise RuntimeError('Preview window did not open')
            child.poll();break
    finally:
        local_host.control(controller, 'stop')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
