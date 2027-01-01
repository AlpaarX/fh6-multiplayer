"""Validate WineDbg hardware watchpoints against our fixture, never the game."""

import hashlib
import os
import queue
import re
import socket
import subprocess
import tempfile
import threading
import time
from pathlib import Path


def main():
    if {name for _, name in socket.if_nameindex()} != {"lo"}:
        raise SystemExit("Run this check inside a network namespace with only loopback.")
    directory = Path(__file__).resolve().parents[1]
    proton = Path.home() / ".local/share/Steam/steamapps/common/Proton - Experimental"
    # shortcut: reuse this session's isolated prefix, initialize a fresh one for CI.
    prefix = Path("/tmp/fh6-native-probe-tests")
    if not (prefix / "pfx").is_dir():
        raise SystemExit("The isolated test prefix /tmp/fh6-native-probe-tests is missing.")
    environment = {**os.environ, "STEAM_COMPAT_CLIENT_INSTALL_PATH": str(Path.home() / ".local/share/Steam"),
                   "STEAM_COMPAT_DATA_PATH": str(prefix), "PROTON_USE_XALIA": "0", "WINEDEBUG": "-all"}
    fixture = directory / "build/debug_fixture.exe"
    debugger = proton / "files/lib/wine/x86_64-windows/winedbg.exe"
    if override := os.environ.get("FH6_FIXTURE_WINEDBG"):
        debugger = Path(override).resolve(strict=True)
        environment["WINEDLLOVERRIDES"] = environment.get("WINEDLLOVERRIDES", "") + f";{debugger.stem}=n"
    commands = [str(proton / "proton"), "runinprefix"]
    events = queue.Queue()
    logs = [f"{time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())} debugger={debugger} sha256={hashlib.sha256(debugger.read_bytes()).hexdigest()}\n"]
    processes = []
    readers = []

    def launch(name, arguments):
        process = subprocess.Popen(commands + arguments, env=environment, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, text=True, bufsize=1)
        processes.append(process)

        def read_output():
            for line in process.stdout:
                logs.append(f"[{name}] {line}")
                events.put((name, line))
            events.put((name, None))

        reader = threading.Thread(target=read_output, daemon=True)
        reader.start()
        readers.append(reader)
        return process

    def wait_for(name, pattern):
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            try:
                actor, line = events.get(timeout=max(0.01, deadline - time.monotonic()))
            except queue.Empty as error:
                raise TimeoutError(f"{name} did not report {pattern}") from error
            if actor != name:
                continue
            if line is None:
                raise RuntimeError(f"{name} exited before reporting {pattern}")
            match = re.search(pattern, line)
            if match:
                return match
        raise TimeoutError(f"{name} did not report {pattern}")

    try:
        target = launch("fixture", [str(fixture)])
        header = wait_for("fixture", r"fixture_pid=(\d+) position=([0-9a-fA-F]+) writer_tid_address=([0-9a-fA-F]+) exception_request=([0-9a-fA-F]+) exception_count=([0-9a-fA-F]+)")
        writer = wait_for("fixture", r"fixture_writer_tid=(\d+)")
        position, tid_address = (int(header.group(i), 16) for i in (2, 3))
        exception_request, exception_count = (int(header.group(i), 16) for i in (4, 5))
        expected_tid = int(writer.group(1))
        assert 0x10000 <= position < 0x800000000000
        assert 0x10000 <= tid_address < 0x800000000000 and expected_tid > 0
        assert all(0x10000 <= address < 0x800000000000 for address in (exception_request, exception_count))
        proxy = launch("proxy", [str(debugger), "--gdb", "--no-start", header.group(1)])
        port = int(wait_for("proxy", r"target remote localhost:(\d+)").group(1))
        assert 1 <= port <= 65535
        script = f'''set pagination off
set confirm off
set debuginfod enabled off
target remote 127.0.0.1:{port}
python
import gdb, os, signal, threading, time
watch=None
timer=None
success=False
stops=[]
def record_stop(event): stops.append(event)
gdb.events.stop.connect(record_stop)
try:
    watch=gdb.Breakpoint("*(int*){position:#x}",type=gdb.BP_WATCHPOINT,wp_class=gdb.WP_WRITE,internal=True)
    assert watch.type == gdb.BP_HARDWARE_WATCHPOINT, "hardware watchpoint unavailable"
    initial=int(gdb.parse_and_eval("*(int*){position:#x}"))
    assert int(gdb.parse_and_eval("*(int*){exception_count:#x}")) == 1
    gdb.execute("set {{int}}{exception_request:#x} = 1")
    for _ in range(4):
        gdb.execute("continue")
        event=stops[-1] if stops else None
        if isinstance(event,gdb.BreakpointEvent) and watch in event.breakpoints:
            value=int(gdb.parse_and_eval("*(int*){position:#x}"))
            expected=int(gdb.parse_and_eval("*(unsigned int*){tid_address:#x}"))
            thread=gdb.selected_thread().ptid
            actual=thread[1] or thread[2] or thread[0]
            assert value > initial and expected == {expected_tid} and actual == expected, (value,initial,expected,thread)
            exceptions=int(gdb.parse_and_eval("*(int*){exception_count:#x}"))
            assert exceptions == 2, "handled exception did not reach the fixture under debugger"
            print("PROXY_WATCH_PASS value=",value,"writer_tid=",actual,"thread=",thread,"handled_exceptions=",exceptions)
            success=True
            break
    assert success, "fixture writer was not identified"
    watch.delete()
    watch=None
    fired=threading.Event()
    stop_count=len(stops)
    def interrupt_fixture():
        fired.set()
        os.kill(os.getpid(), signal.SIGINT)
    started=time.monotonic()
    timer=threading.Timer(0.25, interrupt_fixture)
    timer.start()
    try:
        gdb.execute("continue")
    except KeyboardInterrupt:
        pass
    finally:
        timer.cancel()
    elapsed=time.monotonic()-started
    assert fired.is_set() and len(stops) > stop_count, "no stop after requested interrupt"
    assert elapsed < 5 and gdb.selected_thread().is_stopped(), "fixture did not stop within five seconds"
    assert int(gdb.parse_and_eval("*(int*){position:#x}")) < 20, "fixture exited before interrupt"
    print("PROXY_INTERRUPT_PASS elapsed=", elapsed, "event=", type(stops[-1]).__name__)
    gdb.execute("set {{int}}{exception_request:#x} = 1")
    pending=False
    for _ in range(4):
        gdb.execute("continue")
        event=stops[-1] if stops else None
        if isinstance(event,gdb.SignalEvent) and event.stop_signal == "SIGABRT":
            thread=gdb.selected_thread().ptid
            assert (thread[1] or thread[2] or thread[0]) == {expected_tid}
            assert int(gdb.parse_and_eval("*(int*){exception_count:#x}")) == 2
            pending=True
            break
    assert pending, "fixture's pending handled exception was not reached"
    print("PROXY_PENDING_EXCEPTION_PASS")
except Exception as error:
    success=False
    print("PROXY_WATCH_FAIL",error)
finally:
    if timer is not None: timer.cancel()
    gdb.events.stop.disconnect(record_stop)
    try:
        if watch is not None and watch.is_valid(): watch.delete()
    finally:
        gdb.execute("detach")
if not success: gdb.execute("quit 1")
end
'''
        with tempfile.NamedTemporaryFile(mode="w", suffix=".gdb") as command_file:
            command_file.write(script)
            command_file.flush()
            result = subprocess.run(["gdb", "-q", "-nx", "-batch", str(fixture), "-x", command_file.name],
                                    capture_output=True, text=True, timeout=20)
        logs.extend([result.stdout, result.stderr])
        assert result.returncode == 0 and all(marker in result.stdout for marker in
                ("PROXY_WATCH_PASS", "PROXY_INTERRUPT_PASS", "PROXY_PENDING_EXCEPTION_PASS")), "GDB watchpoint/interrupt/exception check failed"
        assert proxy.wait(timeout=10) == 0, "WineDbg did not detach cleanly"
        assert target.wait(timeout=20) == 0, "fixture did not finish after detach"
        for reader in readers:
            reader.join(timeout=2)
        assert any("fixture_complete=PASS position=20 handled_exceptions=3" in line for line in logs), "fixture did not complete or detach swallowed its pending exception"
        print("PASS: writer identified, bounded interrupt succeeded, pending exception preserved through detach.")
    finally:
        for process in reversed(processes):
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)
        for reader in readers:
            reader.join(timeout=2)
        path = directory / "recordings" / ("winedbg-patched-fixture-test.log" if override else "winedbg-proxy-test.log")
        with path.open("a", encoding="utf-8") as output:
            output.write("".join(logs))
        for line in logs[-25:]:
            print(line, end="" if line.endswith("\n") else "\n")
        print(f"Log: {path}")


if __name__ == "__main__":
    main()
