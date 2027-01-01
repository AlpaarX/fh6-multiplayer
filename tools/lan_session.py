#!/usr/bin/env python3
"""Launch this PC's private LAN relay or native game client from a room file."""
import argparse
import ipaddress
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('role', choices=('server', 'client'))
    parser.add_argument('--config', type=Path, default=ROOT/'lan-room.json')
    parser.add_argument('--background', action='store_true')
    args = parser.parse_args()
    config_path = args.config.expanduser().resolve()
    try:
        config = json.loads(config_path.read_text())
        address = str(ipaddress.IPv4Address(config['server']))
        room = bytes.fromhex(config['room'])
        port = config['port']
        if len(room) != 16 or type(port) is not int or not 0 < port < 65536:
            raise ValueError('invalid room or port')
    except (OSError, ValueError, KeyError, TypeError) as exc:
        parser.error(f'{config_path}: {exc}')
    if args.background:
        unit = 'fh6-lan-relay' if args.role == 'server' else 'fh6-network-client'
        if subprocess.run(['systemctl', '--user', 'is-active', '--quiet', unit]).returncode == 0:
            print(f'Already running: {unit}')
            return 0
        command = ['systemd-run', '--user', f'--unit={unit}', '--collect', f'--working-directory={ROOT.parent}/Forza Horizon 6']
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'XDG_RUNTIME_DIR', 'DBUS_SESSION_BUS_ADDRESS'):
            if key in os.environ:
                command.append(f'--setenv={key}={os.environ[key]}')
        subprocess.run([*command, sys.executable, str(Path(__file__).resolve()), args.role,
                        '--config', str(config_path)], check=True)
        return 0
    if args.role == 'server':
        # Replace the wrapper so the service owns the actual relay process.
        os.execv(sys.executable, [sys.executable, '-u', str(ROOT/'tools/pose_relay.py'),
                                 '--bind', address, '--port', str(port), '--room', room.hex()])
    env = {**os.environ, 'FH6MP_ROOM': room.hex(), 'FH6MP_RELAY_IP': address,
           'FH6MP_RELAY_PORT': str(port), 'FH6MP_PEER_ID': '1'}
    os.execve(sys.executable, [sys.executable, '-u', str(ROOT/'tools/run_spawn.py'), '--network'], env)


if __name__ == '__main__':
    raise SystemExit(main())
