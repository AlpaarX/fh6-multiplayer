#!/usr/bin/env python3
"""Run a bounded Solo spawn experiment; synthetic fixture uses its own prefix."""
import argparse
import datetime
import hashlib
import os
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
group = parser.add_mutually_exclusive_group()
group.add_argument("--chat-off",action="store_true",help="close only the multiplayer chat overlay and release its keyboard hook")
group.add_argument("--stop-test", action="store_true", help="request cooperative shutdown of the current bounded local test")
group.add_argument("--fixture", action="store_true")
group.add_argument("--module-fixture", action="store_true")
group.add_argument("--module-copy-trial",action="store_true",help="60-second local appearance-copy control; no model or livery import")
group.add_argument("--module-observe", action="store_true", help="60-second engine callback observer, no car creation")
group.add_argument("--application-network", action="store_true", help="legacy application hook network route")
group.add_argument("--module-network", action="store_true", help="engine callback network route (same as --network)")
group.add_argument("--observe", action="store_true", help="temporary application hook, no native creation calls")
group.add_argument("--observe-long", action="store_true", help="80-second hook-only stability check, then 60 seconds after cleanup")
group.add_argument("--trial", action="store_true", help="spawn, retain ten seconds, remove and observe cleanup")
group.add_argument("--spawn", action="store_true", help="spawn for up to ten minutes; F10 removes and exits")
group.add_argument("--network", action="store_true", help="one network peer lifecycle; config in FH6MP_* environment")
group.add_argument("--hotkeys", action="store_true", help="F6 spawns a copy of the current car; F10 removes; F7 stops")
group.add_argument("--recover-idle", action="store_true", help="restore this exact orphaned hook only after native ownership is empty")
group.add_argument("--windows", action="store_true", help="read-only Win32 game-window metadata")
parser.add_argument("--background", action="store_true", help="run --hotkeys or --network as a managed user service")
parser.add_argument("--prefix", type=Path, help="Steam compatdata directory containing pfx")
parser.add_argument("--proton", type=Path, help="Path to the Proton launcher")
args = parser.parse_args()
if args.background:
    if not (args.hotkeys or args.network):
        parser.error("--background requires --hotkeys or --network")
    unit = "fh6-network-client" if args.network else "fh6-spawn-hotkeys"
    active = subprocess.run(["systemctl", "--user", "is-active", "--quiet", unit]).returncode == 0
    if active:
        print(f"Helper already running: {unit}; F7 in game requests cleanup.")
        raise SystemExit(0)
    command = ["systemd-run", "--user", f"--unit={unit}", "--collect", f"--working-directory={root.parent}/Forza Horizon 6"]
    for key in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "XDG_RUNTIME_DIR", "DBUS_SESSION_BUS_ADDRESS",
                "FH6MP_ROOM", "FH6MP_RELAY_IP", "FH6MP_RELAY_PORT", "FH6MP_PEER_ID", "FH6MP_ANCHOR"):
        if key in os.environ:
            command.append(f"--setenv={key}={os.environ[key]}")
    forwarded = ["--network" if args.network else "--hotkeys"]
    for option, value in (("--prefix", args.prefix), ("--proton", args.proton)):
        if value is not None:
            forwarded.extend([option, str(value.expanduser().resolve())])
    subprocess.run([*command, sys.executable, str(Path(__file__).resolve()), *forwarded], check=True)
    print(f"Helper started: {unit}; F7 in game requests cleanup.")
    raise SystemExit(0)
subprocess.run(["make", "-C", str(root), "spawn"], check=True)
proton = args.proton or Path.home() / ".local/share/Steam/steamapps/common/Proton - Experimental/proton"
prefix = Path("/tmp/fh6-native-probe-tests") if (args.fixture or args.module_fixture) else args.prefix or Path.home() / ".local/share/Steam/steamapps/compatdata/3750441605"
proton = proton.expanduser().resolve()
prefix = prefix.expanduser().resolve()
if not proton.is_file() or not prefix.is_dir():
    parser.error("Existing Proton installation/prefix missing")
binary = (root / "build/spawn_once.exe").read_bytes()
runtime = root / "build/runs" / f"spawn-{hashlib.sha256(binary).hexdigest()[:16]}.exe"
runtime.parent.mkdir(exist_ok=True)
try:
    with runtime.open("xb") as stream:
        stream.write(binary)
except FileExistsError:
    if runtime.read_bytes() != binary:
        parser.error("Runtime image collision")
env = {**os.environ, "STEAM_COMPAT_CLIENT_INSTALL_PATH": str(Path.home() / ".local/share/Steam"),
       "STEAM_COMPAT_DATA_PATH": str(prefix), "PROTON_USE_XALIA": "0", "WINEDEBUG": "-all"}
mode = "chat-off" if args.chat_off else "stop-test" if args.stop_test else "module-fixture" if args.module_fixture else "module-copy-trial" if args.module_copy_trial else "module-observe" if args.module_observe else "module-network" if args.module_network else "application-network" if args.application_network else "network" if args.network else "fixture" if args.fixture else "windows" if args.windows else "observe-long" if args.observe_long else "observe" if args.observe else "trial" if args.trial else "hotkeys" if args.hotkeys else "recover-idle" if args.recover_idle else "spawn" if args.spawn else "preflight"
stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
log = root / "recordings" / f"spawn-{mode}-{stamp}.log"
print(f"Log: {log}", flush=True)
with log.open("x") as output:
    process = subprocess.Popen([str(proton), "runinprefix", str(runtime), f"--{mode}"], env=env,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    for line in process.stdout:
        output.write(line)
        output.flush()
        print(line, end="", flush=True)
    status = process.wait()
    output.write(f"exit={status}\n")
raise SystemExit(status)
