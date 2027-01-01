# Airbreak game-exit investigation — 2026-10-31 JST

## Current result — periodic restoration passed, 09:06 JST

Fixed the omitted periodic sequence: disable movement, restore original hook
code, restore original callback for one second, substitute callback again,
reapply the hook and refresh the movement lease. The ten-second schedule is
anchored rather than restarted after each window, and the extra 300-ms delay
inside each refresh has been removed. Initial setup retains its existing
300-ms settling delay. This follows the reference's periodic ordering/cadence;
it does not establish the exact internal termination mechanism.

The idle diagnostic now shares its guard state with normal cleanup, avoiding
an error path where a local guard could remain installed while global cleanup
freed the allocation. Aborted/incomplete diagnostics cannot pass. The keyboard
controller applies the same periodic sequence and retains its process handle
for 60 seconds after final cleanup, including F8-off followed promptly by F9.
Default activation is re-enabled, initially OFF.

Validation completed on the same game process, Linux PID 239913:

- Periodic idle: **PASS**, six windows, 60+ seconds of hook exposure and
  **30 seconds after cleanup**. Log:
  `recordings/airbreak-window-idle-20261031-000025-448339.log`.
- Active native hover and bounded forward/up-and-back movement: **PASS**,
  **180 seconds**, **18 windows**, **1,956 completed updates**, original
  instructions/callback restored, allocation freed, then **60 seconds survived
  after cleanup**. Log:
  `recordings/airbreak-active-window-20261031-000208-424754.log`.
- Final synthetic fixture: **PASS** for hover, target changes, clean-window
  cycle, callback/protection restoration, gravity and worker survival. Log:
  `recordings/airbreak-fixture-20261031-000626-175532.log`.

Fresh read-only postcheck confirms original `f3 0f 10 4f 24` hook bytes and
callback `base+0x053fda10`. Structured result:
[airbreak-periodic-stability-result.json](../recordings/airbreak-periodic-stability-result.json).
The helper may now be waiting OFF from `airbreak-20261031-000644-425718.log`;
check its process/log before starting another.

**Limits:** ordinary physics resumes during each one-second window; this can
produce a pause or dip. The automated run was around 12 updates/second, so
foreground keyboard use, higher frame rates and durations beyond this trial
remain unverified. The evidence supports a stability fix for the tested path
and interval, not seamless or unlimited stable flight.

## Historical evidence (superseded status statements below)

**Read-only follow-up:** normal Solo driving is stable, and the original
integrity callback has now been observed executing naturally with its live
object. Its caller-return lead is RVA `0x053c366e`, inside protected code.
Handled illegal-instruction exceptions occur during this stable session; their
presence alone does not identify the exit cause. See the new evidence and
limits in [integrity-callback-audit.md](integrity-callback-audit.md).
No new live hook trial or stability fix; activation remains disabled.

## Follow-up audit — 2026-10-31 JST

No game or helper was running at the follow-up inspection. No new live hook
trial was attempted after the three failures. The doubtful assumption remains
that callback substitution plus a later restoration provides the same behavior
as the reference's periodic protocol.

Rechecked the cached Luna source against its recorded SHA-256
`297e10b800972b5131b11c8ffa3862d1c86b7733302a4856eebc31668a53d14f`.
`StartCrcTimer` / `CrcTimerTick` (lines 46599–46643) schedule a callback every
10,000 ms, restore hook code then the callback, wait 1,000 ms, then substitute
the callback and reapply code. Our staged diagnostic waits 8,000 ms after each
previous cycle, spends 1,000 ms clean and another 300 ms after substitution
before patching. These are different schedules; timing equivalence and game
compatibility are unproven. The shared restore-code-before-callback order is
consistent with the reference. Do not describe the staged candidate as an
exact port or infer that timing is the confirmed cause.

The replacement bytes `c2 00 00` are `ret imm16` with zero stack adjustment.
They do **not** set a return register to zero. The reference uses a `c3` return;
both preserve the existing return register. The original callback's return
contract is not established. The saved text snapshot at its address does not
provide usable disassembly; decoding it as if it were executable instructions
would not establish that contract. A future unmodified session can supply a
read-only byte sample; no debugger attachment is needed for that read.

Fixed a separate result-reporting defect in `idle_hook_test`: F9 previously
broke out without failing the test, and post-cleanup observation was skipped
when an earlier step failed. A passing verdict now requires the full requested
duration, successful cleanup, and the full 30-second post-cleanup observation.
An aborted test still cleans up and watches for delayed exit, but cannot pass.
The shared observer also treats process-query errors as failures.

Offline verification in the isolated fixture prefix:

- `--delayed-exit-probe`: PASS. A synthetic child is initially alive, exits
  two seconds later with Windows code `0`, and the retained-handle observer
  detects that exit and rejects survival. Evidence:
  `recordings/airbreak-delayed-exit-probe-20261030-233902-124016.log`.
- `--fixture`: PASS for hover, target updates, clean-window cycle, original
  callback/protection restoration, gravity resumption and worker survival.
  Evidence: `recordings/airbreak-fixture-20261030-233909-675411.log`.
- `--exit-probe`: PASS for synthetic exit code `0xe0424648`. Evidence:
  `recordings/airbreak-exit-probe-20261030-233915-163150.log`.

Next live step is an unmodified Solo session with read-only exit monitoring
and a fresh build/process identity check. The periodic-window diagnostic is
still untested; do not restart failed persistent-hook variants. No stability
fix is claimed from these offline results.

**Correction: the 60-second trial failed after restoration.** Steam records
game PID 137543 exiting at 00:46:47 JST, approximately 1.8 seconds after the
helper logged its final alive check at 00:46:45.233. The process handle had
already been closed, so the final Windows exit code was lost. The user noticed
the game closing. The assistant's claim of a passed full stability check was
premature. See [post-cleanup evidence](../recordings/airbreak-post-cleanup-failure.json).
Default live airbreak is disabled again, and no game/helper remains running.

The doubtful assumption is that substituting the callback continuously and
restoring it once is equivalent to Luna's full periodic clean-window protocol.
The unguarded exit, original active-airbreak exit, and delayed guarded exit
mean further repeats of this approach should stop. Stable airbreak is unfinished.

Prepared offline: `refresh_integrity_window` returns code/callback to original
for one second before reapplying the idle hook. The synthetic hover/refresh/
cleanup/gravity fixture passes at
`airbreak-fixture-20261030-155159-464841.log`. `--window-idle-test` is staged
for 60 seconds with periodic windows and a **30-second post-cleanup watch**;
this changed protocol has not run live. Do not infer it fixes the game from
the synthetic fixture. The diagnostic now retains its handle after restoration,
so future results cannot silently omit an exit a few seconds later.

**Latest: guarded idle validation passed, active controller updated.**
The same live game survived both the 15-second guarded test
(`airbreak-guarded-idle-20261030-154452-004090.log`, 319 receiver updates) and
the **60-second guarded test**
(`airbreak-guarded-idle-long-20261030-154543-330427.log`, **3,312 updates**).
Each restored the original hook bytes and checker callback, freed the remote
allocation and reported the game still alive. The unguarded reproduction had
exited after 4,587 ms. This supports the missing integrity setup as the cause
of that failure; it is not yet proof of long-running active-airbreak stability.

The controller now installs that callback substitution before its code hook,
and on OFF/focus loss/exit first quiesces and restores the hook, then restores
the checker callback, then releases its allocation. The combined synthetic
hover/vertical-target/gravity/guard-restoration fixture passes:
`airbreak-fixture-20261030-154641-502098.log`. Default live entry is re-enabled
for the updated build, starting OFF. Active movement still needs the user
retest; a helper may be waiting from
`airbreak-20261030-154718-783490.log`. Earlier disabled-entry statements below
describe the investigation before these successful validations.

**Follow-up: idle hook reproduced the exit without movement.** A fresh game
stayed alive under read-only observation for roughly 167 seconds, then exited
4,587 ms into the idle-hook test, with **Windows exit code `0x00000000`**.
The independent read-only monitor captured the same code. There were zero native
setter calls; the latest observed receiver counter was 60. Evidence:
[idle diagnostic](../recordings/airbreak-idle-hook-20261030-153019-087912.log) and
[exit monitor](../recordings/airbreak-watch-20261030-152729-267836.log).
The persistent code hook is sufficient for this failure; native transform
calls are not required. This strongly supports checking the omitted integrity
setup, but does not identify the exact internal termination callback.

**Candidate prepared, not live-tested:** `integrity_guard.h` implements the
temporary callback substitution described by the pinned Luna source. It verifies
the exact 27-byte first matching constructor at RVA `0x053e57f2`, derives the
callback slot at `0x07175d30`, requires its original value `base+0x053fda10`,
and uses the verified existing `ret 0` function at `base+0x0042ea40`. It changes
only an aligned eight-byte callback field while target threads are checked and
suspended, preserving page protection. Cleanup restores original hook code
before restoring the checker callback and releasing the allocation.

The synthetic callback/protection round trip passes:
[guard fixture](../recordings/airbreak-guard-fixture-20261030-153610-648816.log).
`--guarded-idle-test` is prepared for a bounded 15-second test with no movement,
but has not been run on a game. Default live airbreak remains disabled. Luna's
separate periodic clean-window timer is **not** implemented here; this candidate
does not establish long-running stability. Both crashed game processes and all
helpers have exited. A fresh Solo session is needed for the next diagnostic.

The launcher now runs an immutable executable copy named by its content hash
under `build/runs/`, so rebuilding diagnostics cannot overwrite an image used
by a running monitor.

**Airbreak movement worked, but stability failed. Live airbreak is disabled
pending diagnosis.** Do not restart the active hook to repeat the same failure.
The ordinary movement/hover fixtures still pass; that does not establish game
compatibility. The user's requested stable airbreak remains unfinished.

## Observed failure

Live log: [airbreak-20261030-152057-294445.log](../recordings/airbreak-20261030-152057-294445.log).
The user confirmed movement, then reported the game closing. Ten consecutive
one-second reports show rising, holding height, and horizontal travel. The last
report has **692 completed airbreak frames** at approximately
`(-267.163,113.965,-6510.863)`. Original game PID 95554 disappeared at
**2026-10-31 00:21:47 JST**, according to Steam and the journal.

The helper then observed focus loss and failed to disable/restore through the
dying/dead process handle. Those errors do not prove removal caused the exit:
focus loss is also a consequence of game termination. Both original game and
helper have exited. Their remote allocation cannot persist into a relaunched
process; no game executable was modified on disk.

No new game crash-report directory or system coredump was found for this exit.
Steam records the actual game process's exit as `-1`, which does not identify
the Windows exception/exit status. The earlier helper did not capture that
status. [Failure summary](../recordings/airbreak-game-exit-summary.json).

## Cause is unproven

The inspected Luna source's `EnsureRuntimeProfileHook` unconditionally calls
`EnsureCrcBypass` before persistent code patches (around source lines 41908–41920).
Our short one-shot trials and persistent airbreak omitted that modification.
Delayed code-integrity detection is therefore a concrete hypothesis, not a
confirmed diagnosis. Do not claim the sparse Steam output proves a clean exit
or that a guessed bypass fixes this.

Other hypotheses remain repeated native orientation/position updates at this
update phase, and exception/unwind behavior through the injected code. The
hook has no registered asynchronous unwind metadata. The successful fixture
tests exercise normal call/return and synthetic setters, not those game-specific
effects. No native fault PC or exception code is available from this attempt.

## Changes after the failure

Live `airbreak.exe` entry now refuses activation, and `run_airbreak.py` reports
that refusal. `--fixture` remains available. `--exit-probe` tested a synthetic
child's known exit code `0xe0424648` and verified dead-process handling without
attempting restoration; see
[exit fixture](../recordings/airbreak-exit-probe-20261030-152618-879850.log).
`end_airbreak` now distinguishes target exit from a live restoration failure.
It must never report original bytes as restored when the process is simply gone.

`python3 tools/run_airbreak.py --watch-game` runs a **read-only** Windows
process monitor for 180 seconds, captures the complete Windows exit code if the
game exits, and requires no debugger, memory writes, code patches or changed
game launch settings. F9 can stop that monitor. The user relaunched the game;
a new read-only monitor may be running. Check the newest `airbreak-watch-*.log`.
Old absolute pointers and PID 95554 are invalid after relaunch.

## Continuation

First establish an unmodified Solo baseline with the new exit monitor. Then
prepare a narrowly controlled diagnostic that distinguishes a persistent idle
hook (no movement/setter calls) from active native updates, with exact exit
status captured in either case. Do not restart the failed live airbreak build
or attach a debugger. Preserve the user's W/S, A/D, Shift-up, Ctrl-down controls
and the goal of continuous movement, while treating stable behavior as required.
