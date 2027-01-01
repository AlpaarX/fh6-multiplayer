#!/usr/bin/env python3
"""Run the bounded Solo movement prototype; default invocation only reads."""
import argparse
import datetime
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
mode = parser.add_mutually_exclusive_group()
mode.add_argument("--fixture", action="store_true", help="test only a synthetic worker in the isolated prefix")
mode.add_argument("--observe", action="store_true", help="briefly install and remove an idle game hook")
mode.add_argument("--move-x-one", action="store_true", help="move the parked Solo car +1 metre in world X")
mode.add_argument("--move-forward", action="store_true", help="move the parked Solo car 3 metres forward")
mode.add_argument("--wait-f8-forward", action="store_true", help="wait up to 300 seconds for foreground-game F8, then move forward once")
mode.add_argument("--repeat-f8-forward", action="store_true", help="repeat F8 forward steps for up to 300 seconds/20 steps; F9 stops")
args = parser.parse_args()
subprocess.run(["make", "-C", str(root), "move-prototype"], check=True)
proton = Path.home() / ".local/share/Steam/steamapps/common/Proton - Experimental/proton"
prefix = Path("/tmp/fh6-native-probe-tests") if args.fixture else Path.home() / ".local/share/Steam/steamapps/compatdata/3750441605"
if not proton.is_file() or not prefix.is_dir():
    parser.error("The existing Proton installation or prefix is missing; no setup changes were made.")
env = {**os.environ, "STEAM_COMPAT_CLIENT_INSTALL_PATH": str(Path.home() / ".local/share/Steam"),
       "STEAM_COMPAT_DATA_PATH": str(prefix), "PROTON_USE_XALIA": "0", "WINEDEBUG": "-all"}
selected = next((name.replace("_", "-") for name, value in vars(args).items() if value), None)
stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
log = root / "recordings" / f"move-{selected or 'preflight'}-{stamp}.log"
command = [str(proton), "runinprefix", str(root / "build/move_once.exe")]
if selected:
    command.append("--" + selected)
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
