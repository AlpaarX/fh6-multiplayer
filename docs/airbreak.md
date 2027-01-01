# Keyboard airbreak — 2026-10-31 JST

**Periodic restoration is implemented and passed the current live trial.**
The game survived 180 seconds of native hover/movement with 18 clean windows,
then 60 seconds after verified restoration. The earlier continuous-substitution
build failed; the complete internal termination mechanism remains unproven.
See [stability results](airbreak-stability.md) and
[structured evidence](../recordings/airbreak-periodic-stability-result.json).

**Visible limitation:** one second every ten seconds restores ordinary physics.
Movement and hover can pause or dip during that interval. This is not seamless
continuous flight. The automated trial ran at roughly 12 updates/second;
foreground keyboard use and higher frame rates still need verification.

## Start and controls

```sh
python3 tools/run_airbreak.py
```

The helper starts **OFF**, with no installed hook. Park in Solo free roam and
keep the game focused. F8 toggles airbreak. While ON, hold W/S for forward/back,
A/D to strafe left/right, Q/E to rotate the car left/right at 60 degrees per
second, Shift to rise, and Ctrl to descend. W/S follow the car's updated heading
after Q/E rotation. Releasing movement keys holds the car in place.

Speed starts at 8 m/s. Each `-` press halves it and each `=` press doubles it,
within 0.5–128 m/s. Numpad subtract/add work too. Speed changes only while the
game is focused, and the selected speed persists across F8 toggles for the
current helper session. Diagonals stay normalized. Mouse/camera movement does
not change the heading.

F8 turns airbreak OFF and restores normal physics. F9 removes the hook and
restores the callback, then retains a read-only exit watch until 60 seconds
after the last cleanup before the helper exits. Leaving the game window also turns airbreak OFF and removes
the hook; foreground the game and press F8 again to reactivate. The session
turns active airbreak OFF after ten minutes but remains listening while OFF,
with no idle timeout. F8 can re-enable it. At activation, speed must be below 0.5 m/s; this parked
check does not apply to commanded movement while active. Avoid changing cars
during the initial test; a detected owner/controller change stops the helper.

The launcher prints its log path under `recordings/airbreak-*.log`. It uses the
existing game prefix. `--fixture` runs only a synthetic worker in the isolated
test prefix. Neither launcher installs dependencies or changes Proton settings.

## What is implemented

The existing player-filtered physics hook now has an explicit airbreak mode.
Every matching natural update locks a single consumer, verifies the two-second
host lease, consumes a complete absolute target through the pending/busy/complete
handshake if available, and otherwise reuses its last target to hover. Position
and orientation are published together: the host stages a separate command
basis, then sets pending; the hook copies that basis into its private active
basis only after claiming the command. It never reads a partially edited
orientation.
It calls the verified native linear/angular velocity setters with zero, restores
the captured three-vector orientation basis through the native orientation
setter, and applies position through the already tested position setter.
The original fourth position component is preserved on each application.

| Operation | Native RVA / interface slot |
| --- | --- |
| Position | `0x031d7280` / `+0x590` |
| Linear velocity | `0x031d7ce0` / `+0x5a8` |
| Angular velocity | `0x03182b20` / `+0x5d8` |
| Orientation basis | `0x031d7110` / `+0x600` |

Startup validates executable SHA-256, loaded PE identity, original hook bytes,
local-player registry/controller/owner chain, and all four live setter vtable
entries and prefixes. `airbreak.c` reuses installation/removal and receiver
checks from `move_once.c`. RX code and RW control pages remain separate.
Every F8 OFF/focus loss/session exit uses the existing checked restoration
and allocation-release path. No debugger, remote movement thread, native
CarModule queue append was added. The updated controller uses the temporary
integrity callback substitution documented in `airbreak-stability.md`; it is
installed only with the hook and restored after the original code is back.
Every ten seconds, movement is disabled, hook code is restored, the callback
is restored for one second, and the callback substitution/hook are reapplied.
The lease is refreshed before movement resumes. Scheduling is anchored to the
original ten-second deadlines; missing a full period stops the controller.

`air_control.h` integrates input by elapsed time with a 50 ms step cap; vertical
motion uses world Y, horizontal movement uses the current Q/E-adjusted car heading.
The host polls at roughly 8 ms, publishes only into an idle/completed command,
refreshes an aligned 64-bit invariant-TSC deadline, and checks player identity
every 100 ms. TSC frequency is calibrated against QueryPerformanceCounter;
startup refuses CPUs without invariant TSC support. A stalled/dead host stops
physics mutation on lease expiry. Separate `air_mode` prevents a disabled or
expired absolute target from falling through into the old relative-move path.

## Validation and limits

[Machine-code fixture](../recordings/airbreak-hook-fixture.log) passes the earlier
receiver, concurrency, ABI/register/flag, and one-shot tests plus absolute
target holding against simulated drift, vertical targets, zeroed linear/angular
motion, captured basis, disabled/expired behavior, metadata preservation, and
normalized continuous keyboard integration. It explicitly verifies that an
expired absolute target cannot execute as a relative movement.

The final host integration fixture passes hover, target updates, the clean-window
cycle, code/callback/page-protection restoration, allocation release, resumed
gravity and worker survival:
`recordings/airbreak-fixture-20261031-000626-175532.log`.
The live idle diagnostic passed six clean windows plus 30 seconds after cleanup;
the active diagnostic passed 18 windows / 1,956 completed native updates and
60 seconds after cleanup. Its bounded forward/up-and-back motion returned to
the original position. Saved sampled positions show about 1.93 m horizontal
travel and 0.785 m rise; five-second reporting does not capture the exact peaks.
Commands for reproducing the diagnostics are `--window-idle-test` and
`--active-window-test`; they modify the running game and the latter moves it.

This holds the transform after the ordinary physics update; it does not install
the separate unproven physics/collision predicate from Luna. Passage through
solid objects is not independently verified. Long-running stability, high-speed
activation, car switching, exceptional unwind recovery and other builds remain
unproven. Normal cleanup removes the hook; killing the host prevents subsequent
movement after the lease expires but cannot itself remove its jump/allocation.
Do not claim lease expiry is equivalent to full cleanup.

## Controls update — 14:07 JST

User confirmed the periodic stability fix works well in foreground use.
Corrected the reversed lateral axis and added yaw/speed controls. The new
machine-code fixture passes all 25 checks, including orientation staging,
atomic command consumption, cardinal strafe, Q/E turns, changed movement
heading and speed scaling/bounds. The host fixture also verifies yaw reaches
the synthetic native orientation setter and survives a periodic window.
Logs: `recordings/airbreak-control-hook-fixture-20261031-050728.log` and
`recordings/airbreak-fixture-20261031-050708-552899.log`. These new controls still
need the user's visual in-game check; the earlier stability protocol is retained.
