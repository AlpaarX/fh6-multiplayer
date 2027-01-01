# Solo movement prototype — 2026-10-30, 23:40 JST

**Own-car position changes now work.** One metre in world X and three metres
along the car's horizontal forward axis were applied through the verified
native position setter in the natural physics-update path. The user confirmed
visible movement and normal driving afterward. Step 2 of 5 is still partial:
continuous airbreak, collision bypass, remote cars and spawning are untested.

## What ran and what was verified

| Check | Result / evidence |
| --- | --- |
| Hook code against synthetic objects | [Fixture log](../recordings/move-hook-fixture.log): rejects other receiver and wrong interface identity, preserves integer registers/flags/stack/XMM state, replays original instruction, preserves fourth position component; eight concurrent consumers execute one command exactly once. |
| Installer/removal against a live synthetic worker under Proton | [Installer log](../recordings/move-installer-forward-fixture.log): one native-style movement, original instruction restored, worker survives. |
| Idle live game hook | [Observation log](../recordings/move-observe-live.log): player hit observed; code restored and allocation released. No movement requested. |
| One metre world X | [Live result](../recordings/move-one-metre-live.log): X `-879.371521` -> `-878.371521`, same Y/Z. [Postcheck](../recordings/move-one-metre-postcheck.json): cache and both physics vectors converge, change persists, frame counter advances, `TracerPid: 0`. |
| Three metres forward | [Retry result](../recordings/move-forward-three-metres-retry-live.log): delta `(2.681415,0,1.345367)`, XYZ `(-878.371765,105.304115,-4870.748047)` -> `(-875.690369,105.304115,-4869.402832)`; restored/released. User confirmed movement and normal driving. |

The first forward attempt timed out while the pending command was still `1`.
It cancelled the request and restored the code; it could not fire later.
That [log](../recordings/move-forward-three-metres-live.log) is retained. The
single retry used a five-second command deadline to accommodate slow
background updates and succeeded. This is not a second movement from the
first request.

## Run

From the game directory, default invocation is **read-only**:

```sh
python3 tools/run_move_once.py
```

For a visible test while the game stays in focus, park in Solo free roam,
then start:

```sh
python3 tools/run_move_once.py --wait-f8-forward
```

Within 300 seconds, foreground the game and **press F8 once**. It re-resolves
the current player, refuses speed >=0.5 m/s, moves three metres forward once,
and removes the hook. There is no installed game hook while it waits for F8.
The wrapper prints and records the log path. The first hotkey workflow recorded
one three-metre move and successful hook restoration/release. The user felt it
worked only once, which was the single-use behavior of that command.

For repeatable steps, use `--repeat-f8-forward`. Each fresh F8 press moves
three metres forward and removes the hook, then listens again. Release F8
between presses. F9 stops; the session also ends after 300 seconds or 20 steps.
The user confirmed this repeat workflow works. The recorded session has at
least **15 applied moves and 15 successful code restorations/allocation
releases**; see [confirmation](../recordings/repeat-movement-confirmed.json) and
[session log](../recordings/move-repeat-f8-forward-20261030-144838-921998.log).
No hook remains installed between presses. F9 stop still needs independent
user verification; the helper also has its time/step bounds.

Final session result: **17** moves, then expiry at the five-minute limit before
the user reported pressing F9. The log says `stopped_by_f9=no`; F9 is therefore
still unverified. [Stop postcheck](../recordings/repeat-stop-verification.json)
confirms no helper processes and the original game instruction bytes present.

First hotkey trial detected F8 correctly but refused because measured car
speed exceeded 0.5 m/s, then exited. This was not a missed keypress. The helper
now logs the measured speed and keeps listening after a moving-car rejection;
brake fully, then press F8 again while the five-minute wait remains active.

`--fixture` uses the existing isolated test prefix. `--observe` installs a
temporary idle hook. `--move-x-one` and `--move-forward` execute immediately,
so use those only while parked in a confirmed Solo session. Do not kill the
tool while it is applying/restoring a hook; normal execution restores it
before exiting. An expired F8 wait has installed nothing.

## Implementation and limits

`move_once.c` validates the existing executable SHA-256 and PE header, original
hook instruction, setter prefix, registry subscription/callback identities,
owner and physics-interface vtables. `move_hook.S` saves flags, volatile integer
registers and XMM0–5, filters the player receiver and physics-interface identity,
then atomically claims one pending request. It builds a target from receiver
`+0x40`, preserves the fourth component bit-for-bit, calls native setter
`0x031d7280` with interface `receiver+0x570`, and records before/after vectors.
The original five-byte instruction is replayed before returning to the game.
It does not clear velocity, lock orientation, or use Luna's incorrect quaternion
write at receiver `+0x40`. The forward test normalizes the horizontal components
of receiver basis `+0xa0` and retains Y.

Installation/removal suspends and checks the target's Windows threads, refuses
IPs in the overwritten instruction or hook, checks an in-flight counter, writes
and verifies the five-byte jump, restores page protection, flushes instruction
cache, and resumes threads. Code is RX and control data is RW in separate pages.
No debugger attachment, arbitrary remote movement thread, native CarModule
queue append, or CRC-check patch was used. Luna's CRC bypass was inspected but
not ported; these short successful trials do not establish long-running hooks.

Keep the experiment bounded and parked. Solo mode is a user-confirmed condition,
not inferred from a memory flag. The host rechecks controller/owner identity
while waiting, but this is not a lifetime-safe API across arbitrary car switches.
The hook has no registered unwind metadata for asynchronous exceptions; the
validated normal call/return path is not proof of exception recovery. Do not
reuse it as a permanent continuous controller yet. Physics consistency has
been observed after small parked moves and confirmed by the user driving, not
under arbitrary displacement, high speed, collisions or a different build.

Sources, caller proof and layout correction remain in
[forzaluna-findings.md](forzaluna-findings.md). Next development is an interactive
movement controller with bounded session/lifetime handling; remote-car creation
and networking remain separate unimplemented work.
