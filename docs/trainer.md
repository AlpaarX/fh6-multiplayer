# Forza Trainer — separate application

Open **Forza Trainer** from the Linux application menu, or double-click
`ForzaTrainer.exe` from the separate Windows trainer ZIP. Enter Solo free roam
first, then press F6. The trainer has its own executable, shortcut, package,
start/stop lifecycle and logs. It requires no multiplayer launcher, server,
room configuration, database or second player. Multiplayer does not start it
and does not provide its F6 menu.

Start with the game in Solo free roam:

```sh
python3 tools/run_trainer.py
```

F6 opens/closes the green menu over the game using a private, nonactivating
transparent window. It does not inject a graphics hook or open chat's shared
rendering state. Up/Down selects a row, Left/Right changes values,
Enter applies, and Escape goes back. F8 stops the standalone helper and restores
its temporary native controls. It can run alongside multiplayer in either
startup order. Multiplayer needs no trainer plugin, broker or special update.

| Control | Behavior |
| --- | --- |
| Set money | Type an amount (0–999,999,999 CR), then Enter. Sets the loaded profile's Main/Credits through the native encrypted setter, checks the native getter, and marks the profile dirty for normal saving. It applies once; subsequent spending works normally. |
| Time of day | Select in 15-minute steps; Enter holds that time through engine updates. Delete on this row restores normal progression. |
| Weather | Default, Clear, Cloudy, Overcast, Rain, Storm. Enter invokes the native weather controls. Default restores the controls present before the first override. |
| Airbreak | Existing parked-player flight hook and cleanup. Close the menu to move: W/S forward/back, A/D sideways, Q/E turn, Shift up, Ctrl down. |
| NPCs | Temporary local traffic/Drivatar suppression, restored when the trainer stops. |

Keep free roam running while applying settings. The profile lookup is asynchronous
and bounded to 120 seconds; the menu reports success only after native readback.
A unique loaded profile and the supported game's object/API identities are
required. Unknown or ambiguous profiles are refused. Money uses no getter hook
or raw encrypted-value overwrite. The optional legacy observer lives under
`diagnostics/trainer/legacy-observer/` and is not included in the trainer.

Time confirmation uses the acknowledged native revision and readback of both
clock values; it does not wait for consecutive stable pre-write frames.
The clock's pause/override flags prevent the normal engine update from immediately
replacing the selected time. Original rate and flags are retained. Weather uses
validated preset names and native settings/set/apply functions. Graceful stop,
lease expiry, and Default/Delete release the corresponding temporary controls.
Changing money is a profile transaction and is not undone when the helper exits.
It affects whichever profile the game loaded at startup. For fresh server money,
XP, garage, and other progress isolated from Xbox saves, install the optional
[server profile provider](server-profiles.md) before starting the game.

Airbreak starts OFF, requires a parked car, and stops on focus loss, pause, car
change, or its 10-minute active limit. It calls the local car's native position,
orientation and velocity setters from the trainer's own WeatherModule update
callback. It does not patch the physics instruction or integrity callback.
NPC ON removes only this trainer's named blockers; other tools' blockers remain.
F7 is left available to multiplayer; F8 stops the trainer.

```sh
python3 tools/run_trainer.py --stop
```

The runner uses immutable executable copies so rebuilds never overwrite a running
helper. The trainer has its own singleton lock; it never acquires the multiplayer
client's native-session lock. Shutdown waits for owned native controls to be restored before freeing
its instance-vtable route. If callbacks are suspended while controls are owned,
resume free roam to let cleanup finish.

## Verification

`make -C . trainer trainer-fixture chat-fixture frame-fixture`
builds the standalone application and fixtures. Current Python suite: 85 tests,
two intentional opt-in skips. Separate executable, private layered-window, native callback and
input fixtures pass. The sanitizer fixture checks clock holding, restoration/lease,
weather calls, unique native profile identity, encrypted setter/getter readback,
exactly-once money application, probe-only behavior, and invalid-object refusal.

Windows fixtures run from `multiplayer/` in an isolated
Proton prefix. Chat/input checks cover disabled multiplayer F6, standalone F6 autorepeat,
navigation, numeric bounds, busy actions, and paired key release. The private layered-window fixture checks transparent text, premultiplied
alpha, successful publication and unchanged foreground focus. Earlier shared
renderer fixtures remain for multiplayer regression coverage.

Standalone painting sets its own body font and transparent text backgrounds,
then restores the caller's DC state. Cold-start graphics and private layered-window regressions reject opaque
white text rectangles; trainer text retains white glyphs on dark panels. Current color preview:
`diagnostics/trainer/cold-start-fixed.png`.

The bounded live environment check is:

```sh
python3 tools/run_trainer.py --world-check
```

It holds time and rain for ten seconds, then restores the original controls.
Read-only native balance verification is `--money-probe`; a deliberate native
transaction is `--set-money AMOUNT`. Both require running free roam for the engine
callback. See timestamped `recordings/trainer-*.log` for live results.


## Independent compatibility verification — 2026-11-04

The multiplayer client was kept byte-for-byte unchanged. A real game plus
loopback relay/simulated peer passed both startup orders. Its CarModule and
SpawningService callback tables remained intact during trainer time/weather
changes and a native airbreak hold (303 updates, zero measured drift). The remote
car received 4,004 movement updates and was removed with its map, audio, skid and
callback resources released. All original callback pointers were restored after
both helpers stopped. This was a one-PC integration check, not a two-PC test.
Evidence: `diagnostics/trainer/independent-peer-coexist/result.json` and its logs.

The trainer uses a private WeatherModule instance-table copy and restores only
that copy. Its UI uses no shared graphics mapping. It does not require another
application to recognize or coordinate with it. Native fixtures cover a foreign
spawn-owner table changing, foreign blocker preservation, original callback
arguments/return values, car changes, pause, lease/stop and quiescent cleanup.

Earlier standalone money verification on 2026-11-04 set 38,500 -> 99,999,999 CR; a separate
read-only native getter run confirmed the new balance after setter cleanup.
Logs: `trainer-20261104-013812-246543.log` and
`trainer-20261104-013918-569194.log`. The final world check passed 564 samples
with steady time and rain .600, then released the route and restored original
controls (`trainer-20261104-014017-013729.log`). Saving across a full game
restart has not been tested.

The time-confirmation regression fix was live-verified in
`trainer-20261104-015255-492207.log`: the pending menu state cleared in 589 ms
(including initial route setup), with zero held-source frames. The following
eight-second time/rain check passed 611 samples and restored native controls.
