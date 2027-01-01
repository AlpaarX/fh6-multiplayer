# Live observation failure and fixture repair — 2026-10-30

Step 2 of 5 remains incomplete. The game exited after both the original and
repaired observers detached. Further game attachments are stopped. Movement
and spawning were not called. The successful fixture regression does not
establish compatibility with this game.

## Linux GDB alternative: fixture attachment blocked

A single fixture-only Linux GDB check was attempted after the caller analysis.
The host rejected attachment with `ptrace: Operation not permitted`; GDB
reported `kernel.yama.ptrace_scope=1`. No watchpoint, interrupt, or detach was
validated through this route. The [fixture log](../recordings/linux-gdb-fixture.log)
preserves the rejection. Kernel settings and privileges were not changed, and
Linux GDB was not attached to the game. This result provides no new live
observation capability.

## Repaired observer: live stability failure at 21:03

After the user confirmed Horizon Solo, the read-only probe found Windows PID
`352`, owner `0x393007c0`, no Windows debugger, and matching cached/physics
position `(-2037.258667, 134.173050, -3133.706055)`. These addresses belonged
only to that process and must not be reused.

Used the hash-verified `fh6_winedbg_preserve.exe` in a single attach/detach
check. Verified the listener was bound to loopback. No watchpoints, breakpoints,
game-memory writes, or game-function calls were requested. Startup/attachment
and immediate checks took `33.846083` seconds. GDB and observer returned zero;
the immediate post-detach probe again reported no debugger and matching positions.

The [captured stop packet](../recordings/game-preserve-detach-20261030-210334.log)
was `T04`, thread `0x188`, RIP `0x14540532e`: the same thread ID and game RVA
`0x0540532e` seen in the earlier run. In the matching WineDbg source, signal
`04` maps to `EXCEPTION_ILLEGAL_INSTRUCTION`. This identifies the debugger stop,
not the cause of the subsequent exit. The earlier saved code snapshot does not
decode reliably around that address, so no instruction-level cause is claimed.

Steam removed Linux game PID `77776` at **21:03:37**, approximately three
seconds after the immediate post-detach check. At the first scheduled stability
sample, 15 seconds later, the probe returned `Game not found in this Wine/Proton
prefix`. The planned 60-second stability check therefore failed on its first
sample. The log's immediate-pass marker is not an overall pass.

The doubtful assumption is that a debugger which works on the fixture can be
attached to this game and detached without affecting its lifetime. Preserving
the pending exception did not resolve the live failure. Do not repeat game
attachments or invoke movement until this compatibility problem is understood.
The existing Steam shortcut was used to relaunch at 21:04; no launch settings
or installed Proton binaries were changed.

## What the live check established

The observer used matching Proton source with the null-context cleanup fix,
a loopback-only listener, and `DebugSetProcessKillOnExit(FALSE)`. The installed
Proton debugger was not replaced. The read-only native probe now also reports
`CheckRemoteDebuggerPresent` so Linux `TracerPid: 0` is not mistaken for proof
that no Windows debugger is attached.

The [saved observation](../recordings/game-thread-inventory-20261030-204330.log)
lists 140 threads. GDB initially stopped in game code at RVA `0x0540532e`, on
Windows thread `392`; that stack did not identify a movement executor. GDB
explicitly detached, both GDB and the proxy exited with status zero, and the
post-detach probe reported `Windows debugger present=no` with matching cached
and physics positions. The game then exited at approximately 20:43:32 local
time. These immediate checks did **not** establish post-detach stability.

The pending Windows exception code was not captured. Neither its identity nor
the cause of the game exit can be recovered from this thread list. The earlier
script's `GAME_INVENTORY_PASS` marker covers only its immediate assertions and
must not be treated as a successful game compatibility test.

## Reproduced detach defect

Inspection of `detach_debuggee` found that it unconditionally continued the
pending debug event with `DBG_CONTINUE`. For an application exception, that
marks the exception handled before the application's handler runs.

A focused fixture test requested its handled custom exception, stopped before
the handler, and detached. The old observer allowed all 20 updates to finish
but printed `handled_exceptions=1` instead of the required `2`. This reproduced
exception loss without using the game. The repaired observer forwards pending
exceptions with `DBG_EXCEPTION_NOT_HANDLED`, while consuming breakpoint and
single-step events as before. The focused test then completed with both
exceptions handled. Both results remain in
[the pending-exception log](../recordings/winedbg-pending-exception-fixture.log).

This is a confirmed debugger defect and fixture repair, **not proof that this
defect caused Forza's exit**. Application-owned breakpoint/single-step handling,
unexpected proxy disconnection, and failure of detach/context APIs remain
outside the demonstrated contract.

## Combined regression

The existing [fixture runner](../tools/check_winedbg_proxy.py) now checks all of these
in one run: handled exception forwarding, known-worker hardware write watchpoint,
watchpoint deletion after helper-thread exit, a timed interrupt, and explicit
detach while a second worker exception is pending. It requires all 20 updates
and a final count of **three** handled exceptions, including the startup one.

```sh
FH6_FIXTURE_WINEDBG=/home/alpaar/.cache/fh6-winedbg/fh6_winedbg_preserve.exe \
unshare --user --map-root-user --net --fork /bin/sh -c 'ip link set lo up
python3 tools/check_winedbg_proxy.py'
```

The combined run passed with writer thread `232` and interrupt time
`0.256633340` seconds. See
[the appended fixture log](../recordings/winedbg-patched-fixture-test.log).
Running this same extended regression against the older observer failed its
final assertion as expected: only two of three exceptions were handled despite
successful interruption and explicit detach. Binary path/hash headers identify
the newer comparison runs in that log.
The namespace restriction and fixture-only failure cleanup remain in place.
Never reuse its terminate-on-failure cleanup against the game.

The [combined patch](../patches/winedbg-observer.patch) includes cleanup,
loopback binding, kill-on-exit policy, and pending-exception preservation.
[Binary provenance](../recordings/winedbg-observer-provenance.json) distinguishes
the older `fh6_winedbg_observer.exe` used live from the repaired
`fh6_winedbg_preserve.exe`, which passes the fixture but failed the subsequent
game stability check described above.

The earlier 20:49 relaunch used the existing Steam shortcut and reached the
Continue menu. Background input had no verified effect; the desktop driver
refused foreground input because it could not confirm focus. No game settings
were changed. Return to Solo free roam and establish a stable baseline before
considering another observation. A safe movement thread/update phase is still
required before any movement call; second-car work remains downstream of that.

The 21:04 relaunch remained black, confirmed by the user. At elapsed 2:00 to
2:29 the process stayed alive, CPU time increased from 3:27 to 4:09, and disk
read bytes increased from 1,517,441,024 to 1,582,223,360. This is activity, not
proof that startup will complete. The latest `PreCrashReport.xml` records
`UI_SCENE=Splash` and `UPTIME=0`, as did the preceding successful launch's
startup report; it does not contain a captured post-detach exception or establish
the black-screen cause. The user was asked to try Alt+Enter once because the
driver cannot focus the window. A subsequent snapshot showed a smaller black
window; recovery is not yet established. No save/cache deletion, launch-option
change, or further restart was attempted.
