> Historical investigation log, beginning 2026-10-30. Status claims below describe earlier stages. See [current tasks](../TASKS.md) and [latest handoff](../PICKUP.md) for current work.

# Private multiplayer investigation

**Current: periodic airbreak restoration passed live stability checks.**
The game survived three minutes of hover/native movement and one minute after
cleanup, with original code/callback restoration verified. The helper is enabled
and starts OFF. Run `python3 tools/run_airbreak.py`; F8 toggles, W/S and
A/D strafe left/right, Q/E turn, Shift rises, Ctrl descends, `-`/`=` halve/double
speed (0.5–128 m/s), F9 removes the hook and finishes its exit
watch. Park before activation. [Controls and limits](airbreak.md).

**Tradeoff:** ordinary physics resumes for one second every ten seconds, so
movement/hover can pause or dip. Foreground keyboard use and higher frame rates
remain unverified by the automated trial. The evidence supports the tested
interval, not unlimited stability. [Results](../recordings/airbreak-periodic-stability-result.json).

## Historical movement investigation

**Own-car movement now works:** [Solo movement prototype](solo-movement.md).
One-metre world-X and three-metre forward moves succeeded in Solo; the user
confirmed visible movement and normal driving. Each temporary hook was removed
and the original code restored. For a single foreground test, run
`python3 tools/run_move_once.py --wait-f8-forward`, then press F8 while
parked in the game. Default invocation without flags only reads. Continuous
airbreak and spawning remain untested; step 2 of 5 is still partial.

**New movement candidate:** [ForzaLuna findings](forzaluna-findings.md).
Its teleport-hook signature matches the saved code and the running Solo
process at RVA `0x031cf327`. A manually reconstructed CPU sample and fresh
controller resolution identify the local player's receiver as its physics
interface minus `0x570`. Movement remains untested; no hook has been installed.
Luna's interpretation of receiver `+0x40` as orientation conflicts with our
verified position getter, so its position/orientation writes need correction.
Step 2 of 5 remains incomplete.

**Resume from [PICKUP.md](../PICKUP.md).** It records the latest Solo-session
read-only refresh, live CarModule membership, debugger-free CPU sampling, and
prototype unwind results. The earlier process-absent/static-only status below
is superseded by that handoff; step 2 of 5 remains incomplete.

## Latest native investigation status — 2026-10-30

**Step 2 of 5 remains incomplete.** The game exited unexpectedly after a brief
thread observation, despite clean debugger exit and an immediate successful
read-only probe. A pending-exception detach bug was reproduced and fixed on
the test program, but the repaired observer also failed the live stability
check. Further attachments are stopped. The fixture regression passes; game
compatibility and the movement executor's thread/update phase remain unproven. See
[the evidence and recovery state](observer-detach.md). Movement, physics after
movement, and second-car creation/removal remain untested.

Caller analysis identifies `RestoreCarPosition`'s `frame_delay` path and connects
its queue consumer at RVA `0x01a6c6e0` to **`CarModule::PostPhysicsUpdate`**.
The [post-physics dispatch trace](post-physics-dispatch.md) establishes method
registration, event-mask insertion, and synchronous engine dispatch through
`KnownEventMap` inside `Simulation::Update`. The active thread, outer-loop
scheduling branch, and external enqueue synchronization remain unproven.
Initialization code needed to extend the scheduling trace is undecodable in
the saved snapshot. No live observation or movement call was performed.

The game reaches its title screen under the existing Steam/Proton setup;
the user confirmed reaching free roam on 2026-10-30.
A 10-minute offline drive and a return to free roam after the latest relaunch
remain unverified; the relaunched game reached the Continue menu.
No multiplayer client or server has been implemented. Remote-car creation,
movement, deletion, and physics ownership must be proven before networking.

## Capture local driving data

Requires Python 3.8 or newer; no packages to install. In the game's HUD & Gameplay
settings, enable Data Out with IP `127.0.0.1` and port `20066`, then run:

```sh
python3 tools/capture.py /tmp/fh6-route.jsonl --seconds 60
```

Drive during those 60 seconds. The recorder binds only to loopback, saves raw
datagrams as base64 with elapsed receive times, and refuses to overwrite files.
It exits with status 1 if no packets arrive. Raw captures are not replayed into
the game. A new filename is required
for each run, including after an empty capture.

Data Out setup reference:
https://support.mozaracing.com/en/support/solutions/articles/70000683812-forza-horizon-6-telemetry-settings-control-mapping-setup-guide

Run checks with:

```sh
python3 -m unittest discover -s multiplayer -v
```

All seven tests passed on 2026-10-30. They check actual loopback delivery,
byte preservation, empty-datagram handling, overwrite protection, invalid
settings, the no-data exit status, decoding, and malformed packet rejection
using synthetic packets. Test listeners use temporary ports so the suite can
run alongside game telemetry.

A 120-second live attempt saved zero packets to
`/tmp/fh6-route-20261030-01.jsonl` before the user enabled Data Out.

After enabling Data Out, a 30-second capture received 2,104 packets and a
60-second capture received 4,377 packets (approximately 73 packets/second).
All were 324 bytes and decoded successfully. Car ID was `4222`, position was
approximately `[-2031.553, 134.173, -3145.491]`, and maximum speed was zero.
The telemetry connection works.

A subsequent 120-second recording captured 954 packets over a 119.121-second
receive span, including 915 samples above 1 m/s. Maximum speed was 66.31 km/h
and maximum displacement from the first recorded position was 152.477 metres.
Position and heading changed during the user's drive, confirming movement
capture. Packet cadence varied: median receive interval was 14.446 ms and the
largest gap was 1.031 seconds. Do not assume a fixed-rate stream.

Preserved raw recording: `multiplayer/recordings/first-drive.raw.jsonl`.
Decoded route: `/tmp/fh6-state-20261030-05.jsonl`.
The decoded route is temporary and can be regenerated from the preserved raw
recording using `decode.py`.

## Decode a captured route

```sh
python3 tools/decode.py /tmp/fh6-route.jsonl /tmp/fh6-state.jsonl
```

The decoder extracts the active flag, game timestamp, car ID, position,
yaw/pitch/roll, telemetry velocity, and speed from the observed 324-byte layout.
It rejects other packet lengths, invalid flags, negative IDs or speed, malformed
base64, invalid elapsed times, and non-finite vehicle values. The destination
must not exist. A failure reports its input line and leaves an incomplete
destination; keep using the original raw capture when retrying.

Velocity is retained in its telemetry frame; conversion to world coordinates
and rotation conventions have not been calibrated. Field layout reference:
https://github.com/viunow/fh6-telemetry/blob/main/src/parser.js

## Observed baseline (2026-10-30)

- Windows x64 executable: `game/forzahorizon6.exe`; title-screen version `461.691`,
  embedded file/product version `6.461.691.0`.
- SHA-256: `b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5`.
- Vulkan detects NVIDIA GeForce RTX 3070 Ti, driver `615.78.08`.
- Existing Steam shortcut ID: `3750441605`. No launch settings or game binaries
  were edited. Opening Steam triggered its automatic client update.
- No local vehicle-control SDK was found in the inspected headers, libraries,
  debug symbols, or executable exports. This does not prove none exists.

## Next gate

Telemetry and native current-car position reads are proven; the native vehicle
control path is not.
Identify and test creation, movement, and deletion of one additional car,
then make it follow the decoded route for 10 minutes without AI or physics
overriding its movement. The offline 10-minute stability/relaunch check also
remains outstanding. Only after those gates pass, build the planned two-player
LAN relay and test it on two Linux PCs.

Static inspection found `FestivalVehicleSpawned`, `FestivalVehicleDespawned`,
`EntitySpawned`, and `NetworkSpawnAiSimulation` strings. These are investigation
leads, not identified functions or usable API addresses. No game memory or
executable bytes have been modified by this investigation.

After the user exited, no game process remained and the preserved capture was
still present. Static inspection located those strings at RVAs `0x641c488`,
`0x641c4a0`, `0x640f220`, and `0x641c440`, respectively. A narrow scan for direct
x64 RIP-relative LEA references in `.text` found none. This does not rule out
indirect references or other instructions, and does not identify spawn routines.

The FH6 Forzavista project's Steam `6.461.691.0` profile matches this executable's
SHA-256, PE timestamp `0x6aba8552`, and image size `0x0b3c0000` exactly. Its native
service registry mapping has now been validated live under Proton. Its documented
features operate panels, windows, and lighting; no vehicle creation or
world-transform interface was established in the inspected sources.
References:
https://github.com/HTTPJXRDN/FH6-Forzavista/blob/main/GameBuildProfile.cs
https://github.com/HTTPJXRDN/FH6-Forzavista/blob/main/NativeCarControl.cs

Do not substitute a relay, overlay, or standalone route viewer for the required
in-game second-car proof. Telemetry capture alone cannot render another player.

## Native registry probe

`native_probe.c` builds a Windows x64 console executable using the installed
Clang, LLD, and Wine headers/import libraries. No packages were installed.

```sh
make -C multiplayer
```

It finds exactly one `forzahorizon6.exe` in its Wine prefix, verifies its on-disk
SHA-256 and loaded PE metadata, and reads the mapped native registry root,
table, slot array, and active slot. A bounded subscription scan checks callback,
handler, and owner identities before resolving the current-car controller. It
also reads the cached vehicle XYZ and a separate physics XYZ, after checking
their respective vtables. It requests only query and memory-read
rights. It has no memory-write, allocation-in-another-process, or remote-thread
imports. Exit codes: `0` means roots were read, `1` means validation/read failure,
and `2` means no game was found in that prefix. Root-read success does not imply
the optional current-car or physics scans succeeded; read their diagnostic lines.
These reads do not prove that we can create, move, or delete a vehicle.

After loading Horizon Solo, run from this game folder:

```sh
STEAM_COMPAT_CLIENT_INSTALL_PATH="$HOME/.local/share/Steam" \
STEAM_COMPAT_DATA_PATH="$HOME/.local/share/Steam/steamapps/compatdata/3750441605" \
PROTON_USE_XALIA=0 \
"$HOME/.local/share/Steam/steamapps/common/Proton - Experimental/proton" \
runinprefix "$PWD/multiplayer/build/native_probe.exe"
```

Use the same Proton version and prefix as the running game. The installed
Proton's `run` path routes through Steam; `runinprefix` directly executes this
diagnostic inside the selected prefix.

Validation performed on 2026-10-30: all seven Python tests and twenty native checks
passed. Native checks ran under Proton Experimental in an isolated test prefix
at `/tmp/fh6-native-probe-tests`; they cover successful and failed reads, pointer
validation, supported/unsupported synthetic PE headers, bounded callback-chain
traversal and identity rejection, cached/physics XYZ validation, and independent
SHA-256 vectors for an empty file and `abc`. The production probe correctly
returned exit code `2` with no game in that prefix. It subsequently read the
registry, current-car controller, and vehicle XYZ in the user's Solo session.

## Native position findings

On this exact executable, the owner vtable RVA is `0x064a3d38`. The owner's
cached XYZ at offset `0x9000` matched telemetry exactly across twenty stationary
samples. A separate capture collected 120 moving samples, reaching 27.14 km/h
and 6.402 metres of native displacement, with a maximum native/telemetry
discrepancy of 0.092128 metres. Reads were not simultaneous. Evidence is saved
in `recordings/native-position-calibration.json` and
`recordings/native-position-moving-calibration.json`.

The owner points to a physics interface at offset `0x7740`. Its vtable RVA was
`0x06c4b5f0` for both observed cars. The live position getter at RVA `0x0317d900`
(virtual offset `0x578`) reads from `interface - 0x530`. The owner cache can lag
this physics position, so writing the cache is not an established control method.

Live disassembly found a likely position setter at RVA `0x031d7280` (virtual
offset `0x590`). It consumes a 16-byte vector, updates position, and invokes
other simulation updates. This routine has **not** been called. Its thread
requirements, reentrancy, lifetime constraints, and interaction with AI are
unverified. Do not call it from an arbitrary remote thread or substitute direct
field writes for the required control proof.

A bounded 16,580,608-byte scan of the current vehicle's allocation mapping
found two objects with matching vehicle vtables, plausible positions, and
enabled animation runtimes. Their validated animation asset tokens were
`NIS_SilviaKs_89` (player) and `TOY_JPNTaxi_Traffic_17` (secondary traffic object).
Both had readable physics interfaces. The taxi's render visibility, current
world membership, AI ownership, and controllability remain unverified. Its
existence is not evidence that this client can spawn a car.

All recorded absolute addresses and process IDs are session-specific. Resolve
the current controller again after a car/session change or relaunch. The client
has not written vehicle state or invoked native game routines.

## Movement call-chain investigation

**Latest caller inspection:** [movement-callers.md](movement-callers.md) records
23 confirmed direct call sites to the higher-level wrapper, its vehicle-state
branches, and the required aligned 48-byte orientation basis. Thread/update-phase
requirements remain unresolved. Step 2 of 5 remains incomplete; movement and
spawning have not been tested. The matching Proton/Wine source has been
[identified and rebuilt in isolation](proton-source.md) with a fix for the
[null-context watchpoint cleanup crash](winedbg-crash.md). The patched debugger
passed worker watchpoint, timed interrupt, explicit detach, and fixture completion
checks. Game-thread context and safe game observation remain unproven; the
later sections retain earlier observations.
Further [owner-slot inspection](owner-slot60.md) connected a named
`ResetPlayerCarInPlace` action to virtual `+0x60`, establishing its retained
vehicle reference and 12-byte state descriptor. The action's executing thread
and update phase remain unverified.

Live code inspection identified a higher-level movement path at RVA
`0x02abd4f0`, which calls `0x02abd8d0`. The path changes vehicle transition
state, applies position through physics virtual offset `0xf70`, applies a
second transform value through `0x600`, zeros vectors through `0x5a8` and
`0x5d8`, and invokes additional simulation methods. Semantic names for every
argument and method have not been established.

Physics virtual offset `0xf70` resolves to RVA `0x031d7380`. It directly
updates position, associated simulation data, and spatial state; it is not
evidence of an asynchronous command queue. Its extra boolean parameter gates
another simulation call. The lower-level `0x031d7280` path also updates related
state. These observations reinforce that a field write is insufficient.

Three bounded hardware-watchpoint observations were attempted on the player's
physics X coordinate. They stopped on `SIGILL`, `SIGSYS`, and `SIGUSR1`,
respectively, before a position write was confirmed. Each watchpoint was removed
and the debugger detached. The final trace is saved in
`recordings/position-writer-trace.txt`. Afterwards the game process remained
present with `TracerPid: 0`.

This debugging path was stopped after three unsuccessful attempts. The doubtful
assumption is that Linux GDB can cleanly expose the simulation writer in this
Proton session with the attempted signal configuration. No simulation-thread
identity or safe native invocation point was established. A Wine-aware tracing
workflow or a verified game dispatch point is required before a movement test.
Passing a signal to the program is distinct from suppressing it; the attempted
configuration preserved delivery to Wine. References:
https://www.sourceware.org/gdb/current/onlinedocs/gdb.html/Signals.html
https://docs.kernel.org/admin-guide/syscall-user-dispatch.html

## WineDbg proxy validation

The replacement debugger workflow passed on our own Windows x64 fixture under
Proton Experimental. `debug_fixture.c` raises a handled exception, starts a
worker that increments an exported counter twenty times, and checks completion.
`check_winedbg_proxy.py` attaches WineDbg, connects GDB through the proxy, requests
another handled exception in the fixture, then verifies a hardware watchpoint
reports the fixture's known writer thread. It removes the watchpoint and detaches
before checking that the fixture completes all twenty updates.

```sh
make -C . debug-fixture
unshare --user --map-root-user --net --fork /bin/sh -c 'ip link set lo up
python3 tools/check_winedbg_proxy.py'
```

This check uses the existing isolated prefix `/tmp/fh6-native-probe-tests` and
refuses to start unless the namespace contains only a loopback interface.
WineDbg's source binds its GDB endpoint to all interfaces, so the namespace
keeps that endpoint isolated without changing host networking. No packages or
system services were installed. Source reference:
https://github.com/wine-mirror/wine/blob/master/programs/winedbg/gdbproxy.c

The extended successful run reported Windows writer thread `240`, counter change
`1 -> 2`, two handled exceptions, and `fixture_complete=PASS position=20` after
detach. The earlier run also passed the writer/detach checks. Logs are appended
to `recordings/winedbg-proxy-test.log`. Running the script outside the isolated
namespace correctly failed before launching a proxy.

This validates the fixture workflow, not Forza compatibility or a safe game
callback. The proxy's failure paths can affect its debuggee's lifetime, so
the fixture runner's terminate-on-failure cleanup must not be reused against
the game. A live observer must detach explicitly and must not forcibly kill
WineDbg as a timeout strategy.

The subsequent live proxy attempt stopped before debugger attachment: reading
the host game's `/proc/PID/mem` from the root-mapped user/network namespace
returned `PermissionError`. The isolated fixture success therefore does not
establish that this approach works with an already-running host game. Do not
start the all-interface proxy on the host as a workaround.

### Native console check: blocked

The native WineDbg console avoids the proxy's TCP listener, but three fixture
attempts did not establish a reliable observer:

1. An untyped `watch *ADDRESS` expression was rejected with a type mismatch.
2. `watch *(int*)ADDRESS` was accepted, but missed the worker's updates; the
   fixture still completed all twenty updates successfully.
3. Selecting the fixture's known writer thread before setting the watchpoint
   timed out after twenty seconds. No fixture or WineDbg process remained
   after the attempt.

The console approach is stopped. The doubtful assumption is that its worker
thread watchpoint and unattended resume/detach behavior is suitable under this
Proton build. `recordings/winedbg-console-test.log` contains the second attempt;
the third timed out before that script wrote a log. These tests used only the
isolated fixture prefix; no native-console debugger was attached to Forza.

After the user confirmed Solo mode again, the read-only probe matched build
6.461.691.0 and resolved the current controller and owner. Cached and physics
positions both reported `(-2020.800049, 134.277893, -3108.400146)` in that sample.
These are session-specific observations, not reusable absolute addresses.

Next prerequisite: establish a debugger workflow with bounded interruption,
worker-thread coverage and explicit detach on the fixture before another live
watchpoint. Movement calls and spawning remain unverified; networking cannot
yet produce a second visible, controlled car.

## Startup black screen after restart

After the in-game warning, the 2026-10-30 restart remained black while the
process continued using CPU and reading data. No debugger was attached. The
input tool could not focus the game for its foreground fullscreen shortcut.

Only `<Fullscreen value="1"/>` was changed to `0` in the prefix's
`ForzaHorizon6/LocalStorage_Shared/ForzaUserConfigSelections/UserConfigSelections`.
The original bytes are preserved beside it as
`UserConfigSelections.before-windowed-20261030-190125.bak`. DLSS, frame generation,
and Reflex were already off and were not changed. The game was restarted,
but its captured image was still black; windowed mode did not establish a fix.
The user also reported no game audio and described the transition as a visible
standard warning/loading screen, followed by leaving fullscreen and two black
windows.

The original `Fullscreen=1` setting was restored. One diagnostic launch used
temporary, game-prefix-scoped Proton logging. That temporary configuration was
removed as soon as the log opened. The run recorded 3,235,880 illegal-instruction
reports plus controller-runtime/COM import errors; their causal relationship to
the startup failure is unproven. The run was stopped to bound logging, and its
log was losslessly archived with a verified round-trip hash under
`diagnostics/startup-20261030-191119/steam-480.log.gz` (5,455,749 bytes).

An unchanged baseline launch was then inspected using WineDbg's `info wnd`
command without attaching a debugger to the game. Its window hierarchy included
the main `App`, a `ForzaFullscreenSh` window, and Xalia overlay windows. The user
then confirmed that the game ran. Startup is usable again with the original
fullscreen setting and logging disabled. The exact cause/recovery mechanism is
unconfirmed; no additional compatibility change was applied. Confirm Solo mode
again before continuing live multiplayer investigation in this new session.
