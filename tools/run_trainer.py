#!/usr/bin/env python3
"""Start the in-game F6 trainer in the existing game Proton prefix."""
import argparse
import datetime
import hashlib
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stop', action='store_true', help='request graceful cleanup of the standalone trainer')
    parser.add_argument('--money-probe', action='store_true', help='observe native credits without changing the balance')
    parser.add_argument('--world-check', action='store_true', help='bounded live time/weather check with restoration')
    parser.add_argument('--set-money', type=int, help='set 0..999999999 CR through the native profile setter')
    args = parser.parse_args()
    if args.set_money is not None and not 0 <= args.set_money <= 999999999:
        parser.error('--set-money must be 0..999999999')
    subprocess.run(['make', '-C', str(ROOT), 'trainer'], check=True)
    proton = Path.home() / '.local/share/Steam/steamapps/common/Proton - Experimental/proton'
    prefix = Path.home() / '.local/share/Steam/steamapps/compatdata/3750441605'
    if not proton.is_file() or not prefix.is_dir():
        raise SystemExit('Existing game Proton installation/prefix missing.')
    binary = (ROOT / 'build/ForzaTrainer.exe').read_bytes()
    runtime = ROOT / 'build/runs' / f'trainer-{hashlib.sha256(binary).hexdigest()[:16]}.exe'
    runtime.parent.mkdir(exist_ok=True)
    try:
        with runtime.open('xb') as out:
            out.write(binary)
    except FileExistsError:
        if runtime.read_bytes() != binary:
            raise SystemExit('Runtime hash collision; refusing to overwrite.')
    if args.stop:
        return subprocess.run([str(proton), 'runinprefix', str(runtime), '--trainer-stop'], cwd=ROOT, env={
            **{k: v for k, v in os.environ.items() if not k.startswith('FH6MP_')}, 'STEAM_COMPAT_CLIENT_INSTALL_PATH': str(Path.home() / '.local/share/Steam'),
            'STEAM_COMPAT_DATA_PATH': str(prefix), 'PROTON_USE_XALIA': '0', 'WINEDEBUG': '-all'}).returncode
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%d-%H%M%S-%f')
    log = ROOT / 'recordings' / f'trainer-{stamp}.log'
    env = {**{k: v for k, v in os.environ.items() if not k.startswith('FH6MP_')}, 'STEAM_COMPAT_CLIENT_INSTALL_PATH': str(Path.home() / '.local/share/Steam'),
           'STEAM_COMPAT_DATA_PATH': str(prefix), 'PROTON_USE_XALIA': '0', 'WINEDEBUG': '-all'}
    if args.set_money is not None:
        env['FH6TRAINER_MONEY_AMOUNT'] = str(args.set_money)
    notice = ('Read native credits; keep free roam running.' if args.money_probe else
              'Set native credits and verify readback; keep free roam running.' if args.set_money is not None else
              'Check time/weather for 10 seconds, then restore controls.' if args.world_check else
              'F6 opens/closes the menu. F8 exits and cleans up.')
    print(f'Log: {log}. {notice}', flush=True)
    with log.open('x') as output:
        return subprocess.run([str(proton), 'runinprefix', str(runtime), '--trainer-money-probe' if args.money_probe else '--trainer-money-set' if args.set_money is not None else '--trainer-world-check' if args.world_check else '--trainer'],
                              cwd=ROOT, env=env, stdout=output, stderr=subprocess.STDOUT).returncode

if __name__ == '__main__':
    raise SystemExit(main())
