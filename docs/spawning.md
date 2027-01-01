Network update2026-11-01: remote models are now selected by peer car ID; see
[remote model loading](remote-models.md). The standalone hotkey path described
below still clones the local car.

# Individual-car spawning investigation — 2026-10-31

Status (2026-10-31, 20:33 JST): **VISIBLE SPAWNING WORKS.** User confirmed
“silvia spawned!” and `recordings/spawn-front-visible-20261031.png` shows the
separate Silvia. Working log: `spawn-spawn-20261031-113218-767805.log`.

The working default native-deep-copies the player's descriptor, selects native
no-driver type7 in that temporary descriptor, and lets the native allocator
choose from slots42/43. Source car and local-controller references are not
changed. Target is 8 metres forward. Load state12 is followed by one native
placement call 0x2ac3e10 and one activation 0x2aa3cc0. Authoritative physics
position remains near target. No repeated movement, full vehicle reset, or
physics hook is needed. Type7 is established by the engine's own no-driver
construction path at 0x2a06a1f, verified against live code.

`python3 tools/run_spawn.py --spawn` retains the car for up to 10 minutes;
F10 requests normal asynchronous unload and then observes the game for60s.
The successful run has now finished: the user confirmed F10 removal, and the
log records original code/callback restoration, allocation release, 60-second
game survival and exit0. No spawn helper remains from that run. `--trial` automatically
removes after10s; default invocation is read-only preflight. Latest fixture has
20 spawn checks plus existing airbreak lifecycle checks passing. Control of the
new car, permanent persistence, and multiplayer synchronization remain untested.

Earlier traffic-category tests loaded and activated but returned underground;
that was a different vehicle type. The following older investigation sections
are historical. Existing player airbreak remains OFF in the working spawn run.

## Repeatable hotkeys

Start a managed session from the workspace:

```sh
python3 tools/run_spawn.py --hotkeys --background
```

F6 spawns a parked copy of the current car 8 metres ahead; F10 removes it and
returns the helper to idle; F7 removes any held car and stops the session.
One car at a time. Park in Solo free roam before F6. Holding F6 does not repeat;
press it again after removal to spawn another copy. Each press re-resolves the
current player's descriptor, position and heading. Each car expires after10min.
Keys act while the game has focus. The background session uses the transient
user service `fh6-spawn-hotkeys`; starting it again reuses the active service.
It does not install a login/startup service.

Repeat mode restores the app hook and original callback immediately after the
car reaches READY. No hooks remain while idle or while the spawned car is held.
F10/F7 briefly reinstall the command hook for normal asynchronous unload, then
restore/free it. Per-cycle cleanup has a1s alive check so respawning does not
wait60s; the session performs a60s watch when stopped. Session mutex prevents
two new helpers from owning spawn state simultaneously.

Latest fixtures: `spawn-fixture-20261031-114427-078778.log` passes hotkey edge,
focus and quit checks plus retaining a car while the hook is restored, reinstall
for removal, all20 native spawn lifecycle checks and the airbreak fixture.
Live verification PASSED in `spawn-hotkeys-20261031-114533-844586.log`:
user confirmed both F6 spawns, F10 removal and F7 removal/stop. Both cycles
restored original code/callback and released allocations. Final session result
completed_cycles=2, survived_60s=yes, exit0. Read-only postcheck
`spawn-hotkeys-two-cycle-cleanup-20261031.json` confirms both cars absent,
original player present and both hooks/callback original. The managed helper
was restarted after this test so the user can use F6 again.

The earlier direct terminal launcher exited143 and the game subsequently
exited unexpectedly; exact causation was not captured. Use `--background` for
the ongoing session. The revised hold lifecycle restores code immediately on
READY and its managed service survived user replies and the complete test.

The natural traffic loading capture is complete. To repeat only when needed,
run the recorder with the current Linux game PID:

```sh
python3 tools/watch_spawn_loading.py --pid 239913 --seconds 300
```

PID and all heap addresses below belong to the current session. Rediscover
them after restarting. The observer resolves manager/simulation each run and
checks PE timestamp, image size, simulation/manager/task vtables, factory slot,
original movement instruction and integrity callback. It never injects or
calls native functions. Its 50-ms polling can miss short-lived states and its
consistency checks cannot prevent allocator address reuse. An absent task is
not proof that its car was unloaded.

## Confirmed path for this build

All code addresses below are RVAs relative to `0x140000000`, executable SHA256
`b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5`.

| Stage | Evidence |
| --- | --- |
| Active simulation | application global `0xa82a8c0`, app `+0x1d0`, manager `+0x20`; simulation vtable `0x64b0cf0` |
| Create one vehicle | simulation virtual `+0x78` resolves to `0x9526b0`; allocates `0x98e0`, invokes vehicle constructor `0x8e2ee0`, submits loader request through `0x2a01040` |
| Natural factory caller | `0x29bf280`, factory call at `0x29bf406`, request label `InitCars`; R9b=1, arg5=0, arg6 points to native string; this is initialization, not proof of the runtime traffic caller |
| Retained creation parameters | vehicle `+0x2e0`; model getter `0x2aadd70`; native copy constructor `0x29849e0`, allocation size `0x6e0` |
| Loader | global `0xa8ab268`; manager vtable `0x6b86270`; pending vector `+0x50/+0x58/+0x60` |
| Request | vtable `0x6b861f0`; state `+0x20`, retained vehicle `+0x28`, simulation context `+0x38`, flags `+0x18/+0x19` |
| Automatic registration | manager processing `0x2a089d0` → `0x2a0a440`; state 5 invokes `0x2a071b0`; at `0x2a072da` calls request context virtual `+0x80`, marks vehicle `+0x300=1`, then state=6 |
| Following phases | state 6 handled by `0x2a06fe0`, can advance to 7; manager then advances 7→8; `0x2a07930` can advance 8→9; ownership across completion remains unproven |
| Individual removal | simulation `+0x88` → `0x9688c0` → `0x29c37f0` → simulation `+0x1e0` (`0x29b9f50`) → vehicle `+0x40` (`0x8f83b0`) → model shutdown `0x2acd080`; then simulation lists are removed |
| Application update | live app vtable `+0x110` = `0xeca570`, calls base `0x2a83760`; sampled on Linux TID 239982 with app `0x14d9e0000` |

The individual factory's ABI has six arguments: simulation, output request
reference, mutable creation parameters, byte option, byte option, native-string
pointer. The factory preprocesses parameters via simulation virtual `+0x1d8`.
Flags/label used by the initialization caller must not be assumed correct for
an additional runtime car. Runtime observed traffic tasks had flags `[0,0]`
and `[2,0]`.

Registration is already part of loader processing: **do not manually call
simulation `+0x80` after requesting a vehicle.** Simulation virtual `+0x88`
(`0x9688c0`) invokes shutdown through simulation `+0x1e0` before removing list
references. **Correction:** the earlier trace stopped at the first unwind
fragment (`0x29b9f50–0x29b9f6c`) and missed the call at `0x29b9ff8`. The complete
preprocessor ends at `0x29ba00b`; it calls vehicle `+0x40`, which removes physics
and scene resources. Do not call vehicle shutdown separately and then repeat
it via simulation removal. Final object destruction/reference ownership after
removal still requires validation.

The manager processing call is present in `0x2a83760` at `0x2a83d39`, and in
the loading wait loop `0x2a0ab50`. Application update execution is now observed
on TID 239982; this supplies a candidate delivery phase. Reentrancy and native
request ownership still require a fixture-validated command before live calls.

## Creation parameters are owned data

The current player's retained parameters identify DB car 4222,
`NIS_SilviaKs_89`. Native strings at `+0x310/+0x330` and retained references
beginning at `+0x358` require native copy/destruction. Raw memcpy is insufficient.
Base model construction stores the same allocated descriptor at `+0x2d8` and
`+0x2e0`. Destruction uses `+0x2d8`, invokes descriptor destructor `0x2987b10`,
then frees `0x6e0` bytes through `0x42e0d0`. The live player aliases matched.
The saved original position at `+0x3f0` is `(0,-1010,0,0)`, with override byte
`+0x422=1`: a staging position, not the current player position.

Vehicle `+0x9450` is its simulation pointer, **not** a model definition.
Vehicle `+0x2f0` points to loaded resource data beginning with the asset name,
**not** creation parameters. Earlier hypothesis artifacts remain in recordings;
`spawn-simulation-factory-live-20261031.json` supersedes
`spawn-player-definition-live-20261031.json`.

`InstantSpawnTraffic` has two booleans and routes to the CarSpawnModule bulk
refresh routine `0x2173060`; it is not a one-car spawn API. Do not invoke it for
the additional-car prototype.

## Validation and remaining work

The initial 30-second parked capture completed with **597 samples, zero skipped
samples**, one consistent queue snapshot. It observed native task state 6 for
`REN_5Turbo_80`, model vtable `0x64a3d38`, context equal to active simulation.
A separate O_RDONLY check showed its registration flag=1, physics object
present, cached position `(0,-1010,0)`. State 6 therefore does not establish
that a car has been placed visibly beside the player.

Evidence is in `recordings/spawn-loading-watch-20261031-054342-473169.jsonl`,
`spawn-native-initcars-20261031.txt`, `spawn-finalization-callers-20261031.txt`,
`spawn-phase-2a071b0-20261031.txt` and the other `spawn-*` recordings.

Before the one-car live test: establish non-player parameter semantics and
request ownership across completion/removal, then fixture-test command delivery
in the observed application update. Run spawn → move →
remove beside the parked player. No arbitrary remote-thread factory calls,
direct queue insertion, or whole-car memory cloning.

## User driving capture: completed

`spawn-loading-watch-20261031-054518-716097.jsonl` completed its full 300 seconds:
**5,967 consistent samples, zero skipped reads, 43 queue changes, 11 distinct
task/model/car-ID combinations**. Saved aggregation:
`spawn-driving-summary-20261031.json`. The observed states were 1, 4, 5, 6, 7,
8. Polling did not observe 2, 3, 9 or 12; their absence does not disprove the
statically traced intermediate states.

Native request flags were both `[0,0]` and `[2,0]`. A traffic-specific Subaru
request used `[2,0]` and creation-position override=0; pool-style requests used
staging positions and override=1. Do not treat the first flag as a normalized
boolean or reuse initialization flags blindly. One request address was reused
for three different vehicles in this capture. Identify a request by more than
its address and never retain an unowned pointer for a native call.

Postcheck `spawn-driving-model-postcheck-20261031.json` found three previously
observed vehicles registered at world positions, three registered at staging
positions below the map, and two addresses whose contents no longer matched
the expected vehicle vtable. The six matching records also matched their
recorded car IDs. This is observational evidence, not a retained lifetime
guarantee: allocator reuse remains possible. In particular, leaving the loader
queue is **not despawning**.

An expanded static scan found another factory wrapper at `0x1a662d0`, with a
six-argument factory call at `0x1a663e0`. It appends ` (CM)` to a request label,
retains the result in its receiver's `+0x140/+0x148/+0x150` vector with a
32-bit tag, and returns the request. This is a candidate CarModule wrapper;
its live receiver has **not** been verified. The first scanner missed direct
callers; a raw relative-call search followed by disassembly from known function
starts confirmed callers at `0x8ac2c4`, `0x19e2595`, and `0x474bf3b`. Evidence:
`spawn-carmodule-create-20261031.txt` and
`spawn-factory-register-callers-20261031.txt`. Other +0x78 matches include
unrelated methods: a slot offset alone does not establish a factory call.

Cleanup tracing distinguishes several additional operations:

- `0x29fa0e0` changes request `+0x18` under the loader lock and signals the
  manager; this is not an identified vehicle despawn API.
- Vehicle virtual `+0x90` (`0x2acc320`) only writes byte `+0x9362`; it is not
  complete activation or removal.
- Vehicle virtual `+0x40` (`0x8f83b0`) calls model shutdown `0x2acd080`, which
  removes physics through `0x2a51650`, releases scene resources and clears
  model `+0x7918`. The complete simulation removal path already invokes this
  virtual method before removing simulation-list references; the first trace
  missed that call because it ended at an unwind-fragment boundary.

The observer has exited normally. Original movement instruction and integrity
callback were revalidated at completion; the game remained alive. No custom
factory, activation or cleanup function was invoked.

## Removal correction and update-thread audit

The full removal chain above is saved in
`spawn-removal-full-29b9f50-20261031.txt`, `spawn-removal-29c37f0-20261031.txt`
and `spawn-removal-9688c0-20261031.txt`. The earlier statement that simulation
`+0x88` omitted physics/scene shutdown was incorrect.

Passive CPU sampling established the application update on Linux **TID
239982**. The broad 1-ms sample produced 877 unwound application-update matches,
including 46 base-update frames; it also lost samples and is an incomplete
recording. A subsequent 12-second capture targeting that thread completed
successfully with **12 samples, zero lost and nine unwound application-update
matches**. The base update preserves live app `0x14d9e0000` in R14; its override
preserves that same receiver in R13. These are PE-unwound frames, not only
stack-word searches. No factory/removal execution was captured by these samples.
Evidence: `spawn-main-thread-confirm-analysis-20261031.json` and its sampler
log; `spawn-main-phase-analysis-20261031.json` contains the broader evidence.

New `verify_spawn_contract.py` independently checks the live pointer chain and
the saved/live code for the full shutdown chain, creation/copy/destructor
entries, and application-to-loader calls. It passed **20 checks** in
`spawn-contract-audit-20261031.json`. This is a read-only code/layout audit,
not a spawn-safety test; the report explicitly keeps `ready_for_live_spawn`
false. No injection, hooks, native calls or memory writes were added.
