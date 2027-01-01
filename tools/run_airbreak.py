#!/usr/bin/env python3
"""Launch the Solo keyboard airbreak controller, initially OFF."""
import argparse
import datetime
import hashlib
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
mode = parser.add_mutually_exclusive_group()
mode.add_argument("--enable", action="store_true", help="enable once when parked and game-focused")
mode.add_argument("--fixture", action="store_true", help="test only a synthetic physics worker in the isolated prefix")
mode.add_argument("--watch-game", action="store_true", help="read-only game exit-code monitor for 180 seconds")
mode.add_argument("--exit-probe", action="store_true", help="test exit-code capture on a synthetic child only")
mode.add_argument("--delayed-exit-probe", action="store_true", help="verify that a synthetic clean exit after an initial alive check fails post-cleanup observation")
mode.add_argument("--idle-hook-test", action="store_true", help="15-second idle hook diagnostic; no movement or native setter calls")
mode.add_argument("--guard-fixture", action="store_true", help="test temporary callback substitution/restoration on synthetic memory only")
mode.add_argument("--guarded-idle-test", action="store_true", help="15-second idle hook test with the referenced temporary integrity callback substitution")
mode.add_argument("--guarded-idle-long", action="store_true", help="60-second guarded idle hook stability test, without movement")
mode.add_argument("--window-idle-test", action="store_true", help="60-second idle diagnostic with periodic clean windows, then 30-second post-cleanup observation")
mode.add_argument("--active-window-test", action="store_true", help="180-second bounded native hover/movement test with periodic windows, then 60-second post-cleanup observation")
args = parser.parse_args()
subprocess.run(["make", "-C", str(root), "airbreak"], check=True)
proton = Path.home() / ".local/share/Steam/steamapps/common/Proton - Experimental/proton"
prefix = Path("/tmp/fh6-native-probe-tests") if args.fixture or args.exit_probe or args.delayed_exit_probe or args.guard_fixture else Path.home() / ".local/share/Steam/steamapps/compatdata/3750441605"
if not proton.is_file() or not prefix.is_dir():
    parser.error("Existing Proton installation or prefix missing; no setup changes made.")
env = {**os.environ, "STEAM_COMPAT_CLIENT_INSTALL_PATH": str(Path.home() / ".local/share/Steam"),
       "STEAM_COMPAT_DATA_PATH": str(prefix), "PROTON_USE_XALIA": "0", "WINEDEBUG": "-all"}
stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
label = "fixture-" if args.fixture else "exit-probe-" if args.exit_probe else "watch-" if args.watch_game else "idle-hook-" if args.idle_hook_test else "guard-fixture-" if args.guard_fixture else "guarded-idle-" if args.guarded_idle_test else "guarded-idle-long-" if args.guarded_idle_long else "window-idle-" if args.window_idle_test else ""
log = root / "recordings" / f"airbreak-{label}{stamp}.log"
if args.delayed_exit_probe:
    log = root / "recordings" / f"airbreak-delayed-exit-probe-{stamp}.log"
elif args.active_window_test:
    log = root / "recordings" / f"airbreak-active-window-{stamp}.log"
binary = (root / "build/airbreak.exe").read_bytes()
runtime = root / "build/runs" / f"airbreak-{hashlib.sha256(binary).hexdigest()[:16]}.exe"
runtime.parent.mkdir(exist_ok=True)
try:
    with runtime.open("xb") as executable:
        executable.write(binary)
except FileExistsError:
    if runtime.read_bytes() != binary:
        parser.error("Runtime executable hash collision; refusing to overwrite a running image.")
command = [str(proton), "runinprefix", str(runtime)]
if args.enable:
    command.append("--enable")
elif args.fixture:
    command.append("--fixture")
elif args.watch_game:
    command.append("--watch-game")
elif args.exit_probe:
    command.append("--exit-probe")
elif args.delayed_exit_probe:
    command.append("--delayed-exit-probe")
elif args.idle_hook_test:
    command.append("--idle-hook-test")
elif args.guard_fixture:
    command.append("--guard-fixture")
elif args.guarded_idle_test:
    command.append("--guarded-idle-test")
elif args.guarded_idle_long:
    command.append("--guarded-idle-long")
elif args.window_idle_test:
    command.append("--window-idle-test")
elif args.active_window_test:
    command.append("--active-window-test")
print(f"Log: {log}", flush=True)
with log.open("x") as output:
    process = subprocess.Popen(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    for line in process.stdout:
        output.write(line)
        output.flush()
        print(line, end="", flush=True)
    status = process.wait()
    output.write(f"exit={status}\n")
raise SystemExit(status)
