# Current engine-audio work — remote audio profile fix, 2026-11-02

REA/Ghidra found an independent native role gate: telemetry factory2a69aa0
rejects audio profile7 and accepts remote profile1 (with resource capability).
Our standalone request wrongly copied the physical no-driver role7. Corrected
only description534 to remote AUDIO_REQUEST_RENDER_REMOTE=1. Car runtime role,
descriptor role7 and engine flag9278 are untouched.2a691a0 also sets remote engine
parameters for profile1. Earlier missing-telemetry=>capability-zero inference was
not established; do not repeat it as fact.

Host/Windows native72-byte gate40-case fixture, async request/attachment/lifecycle,
65 request lifetimes, source ASan/UBSan and full CarModule fixture pass.
Current candidate9ca34cdf1d242fe19eb50fe0ddb44265993413f33d84f97d262625c618bd23c1.
Audible sound UNCONFIRMED. Fresh parked readiness question pending before one30s
Ferrari F50 trial+60s cleanup watch. No live attempt for this candidate yet.
See diagnostics/presentation/audio-remote-profile-fix-20261102/README.md.
REA/Ghidra MCP analysis session closed; toolchain remains installed and usable.
Native map/minimap markers still pending; shared NPC/destruction later.

---

# Current work — native audio live capture blocked on missing telemetry, 2026-11-02

Engine sound remains UNCONFIRMED. Stop further live retries in this session:
three live attempts were used, and the last is diagnostic evidence rather than
an audible success. Native map/minimap markers remain next; shared NPC/object
destruction stays deferred.

Live outcomes:
1. recordings/network-test-20261102-103759-852831.log: request preparation
   refused error46. Native constructor always creates event pair8218/8220 and
   default resource8248/8250; the old all-zero guard was incorrect. Cancellation
   also exposed a stale host SP_REMOVE write over SP_UNLOADING, causing failed
   state7/error8 with a retained native unload request. Narrow recovery of this
   exact private command to SP_UNLOADING completed its original request. Hook
   restored, allocation freed; independent O_RDONLY 60s survival passed.
2. recordings/network-test-20261102-104315-808894.log: base-object ownership fix
   submitted actual native audio, but completion attachment refused error60.
   Ordinary unload/restoration/free passed (1s check), no crash.
3. recordings/network-test-20261102-104557-623332.log: diagnostic capture returned
   reason2, completion_status96 (0x60), result_mask15 (0x0f),
   interface_vtable0x146b6abf0 (supported queued audio interface). Resource and
   interface shared pairs present; BOTH telemetry pointers absent. No occupied
   owner fields. No detailed RPM updates ran. Final 60s cleanup watch PASSED: native car removed, hook restored, allocation
   released, process survived. Test exited with failure as expected (no audio).

Doubtful assumption: every native audio completion has a nonempty telemetry pair.
The stock attachment2aa3140 permits empty telemetry and skips initial parameter
updates; our adapter requires all three result pairs. Simply relaxing this guard
would not establish engine sound or provide the missing detailed RPM telemetry.
NEXT SESSION: determine supported native telemetry creation/eligibility using the
captured status0x60 and native pipeline, before another live listening test.
Do not spoof runtime roles or restore quarantined engine-enable method.

Implemented fixes now passing host/Windows relocated audio fixture, source
ASan/UBSan and full native module fixture:
- Recognize/validate constructor-created base shared objects by exact control
  vtables. Retain the event pair into description4f8/500 before native constructor
  MOVES it. Default resource remains owned by car until stock attachment replaces
  it through ordinary native reference release.
- Host remove now writes cancellation only, preserving an unload already started
  by native code. Regression pulses a repeated host removal during SP_UNLOADING.
- Audio failure ends the isolated diagnostic session, preserves failure exit,
  and completes 60s cleanup monitoring instead of waiting for a model change.
- Persist attachment reason/status/result mask/interface vtable/occupied offset.
- PIC fixture mapping rounds up to cover code growth beyond4096.

Current local candidate SHA ba91203bb8f8a8cb97e1d066436f200243065d892ba9de336b7625bcf2458387.
Opt-in --native-audio only; normal launcher audio and actual peer RPM replication
are not complete. No signed package/feed publication. Archived candidates and
fixtures in base-objects-fix/ and attachment-diagnostics/ under this evidence dir.
Previous verified fixed-loader fallback ef59646ae22b6ff508b65a74366c8f2b107c0aafaf7440362f38ef6834ebe75e
is at diagnostics/presentation/database-reference-fix-20261102/spawn_once.exe.
Never restore the published helper with the database-reference defect.

---

# Current work — live native audio controller built, 2026-11-02

Actual audio request submission, result-only completion and guarded engine-side
attachment are now connected to CarModule PostPhysicsUpdate. Native detailed
parameter, transform and interface flag updates run on the extra car. The
isolated diagnostic cycles its RPM; it never calls the quarantined engine-enable
method or changes the car runtime role. This is opt-in via --native-audio,
not enabled by the normal launcher. Real peer RPM transport remains pending.

Host/Windows relocated controller fixtures, source ASan/UBSan, full native module
fixture and diagnostic launch-boundary tests pass. Cancellation holds executable
memory until native callback leases drain; full 32 KiB allocation retains the
existing PC/register/stack cleanup guards. Command layout remains 960 bytes.

Candidate helper SHA d92df134810936ac731cb1cbef70f84df83bc8dc98df274e51d544c88727b987.
Evidence: diagnostics/presentation/audio-live-integration-20261102/.
No live audio trial yet. Fresh parked readiness requested before a 30-second
Ferrari F50 listening test and 60-second post-cleanup survival check.
Engine sound is UNCONFIRMED. Do not equate mocked backend fixtures with audibility.
No signed package/feed publication. The previous fixed-loader fallback is archived
under diagnostics/presentation/database-reference-fix-20261102/spawn_once.exe
(SHA ef59646ae22b6ff508b65a74366c8f2b107c0aafaf7440362f38ef6834ebe75e).

---

# Remote presentation investigation — 2026-11-02

**Presentation trials are now paused after a live game crash.** The engine-on
call was removed from active native code. Python refuses every presentation
trial option before launching tools; rebuilt native clients also refuse those
environment flags before opening the game. Subsequent offline review found a
shared database ownership defect: stock-parts consumes its database reference,
so the caller must retain before transfer. This is fixed locally and passes
a65-load regression. See [fix evidence](../diagnostics/presentation/database-reference-fix-20261102/README.md).
The local helper is now the fixed build; the signed release/feed is unchanged.
A20s Ferrari loader trial passed813 pose updates, normal unload and60s survival.
Independent read-only checks found the proxy absent, original module/app state,
and database reference count9 before/after. This validates the loader fix in
that trial; sound remains unresolved and presentation modes stay disabled.
Do not start another native trial or treat prior fixture passes as live safety.

Native wheel spin and steering **work visually in local diagnostics**. The user
confirmed steering on the mirrored Audi trial and spinning wheels on the
independent Ferrari trial. Engine sound **failed** the independent RPM sweep.
Presentation is not yet replicated over UDP or enabled in normal sessions.
No candidate was published. Driving jitter remains unresolved.

## Verified native inputs and methods

Offsets below are relative to the verified physics interface, for the current
Steam executable fingerprint only. Loaded code, not disk `.text`, was inspected.

| Value | Source field | Proxy native method |
| --- | --- | --- |
| Wheel count | `+0x6810` | vtable `+0x208`, RVA `0x31c6350` |
| Wheel phase, radians | `+0x253c + wheel*0xac0` | vtable `+0x928`, RVA `0x31dc860` |
| Wheel angular speed, rad/s | `+0x2540 + wheel*0xac0` | vtable `+0x950`, RVA `0x31dc820` |
| Steering, radians | `+0x21a8` | vtable `+0x1358`, RVA `0x31d7920` |
| Engine angular speed, rad/s | `+0x1b0` | vtable `+0x668`, RVA `0x31d5f50` |

The steering setter rebuilds wheel orientation using the proxy's own chassis;
source suspension, wheel matrices, controls and tuning are not transplanted.
Four wheels are required by these diagnostics. Source membership, type,
simulation and physics are validated; retain/read/release is balanced.
Invalid count or non-finite/out-of-range presentation input cancels normally.

Current engine speed was independently compared with 192 live Data Out samples.
`physics+0x1b0 * 60/(2*pi)` matched the float at packet offset 16 to within
0.000082 RPM. Earlier `+0x248` lookup reports a fixed limit, not current RPM.
Evidence: `diagnostics/presentation/engine-rpm-comparison.json`.

## Trials and honest outcomes

1. `network-test-20261102-051220-349140`: 30-second Audi 3917 mirror, 1660 native
   updates, maximum observed gap 106 ms. User saw steering; wheels/audio were
   inconclusive with identical source/proxy model and RPM. 409 read-only paired
   source/proxy samples confirm corresponding steering, phases, wheel speed
   and RPM changed. Normal unload, callback restoration, allocation release and
   60-second survival passed. Visual success is separate from lifecycle success.
2. `network-test-20261102-051723-059198`: 30-second Ferrari 342 isolated sweep,
   1814 updates, gap 77 ms. User: "didn't hear anything, wheels were spinning".
   Wheel animation confirmed; engine audio failed. Source movement reached
   approximately 55 km/h, so this was not a fully stationary-source trial.
   The proxy's RPM sweep was independent of source RPM. Normal cleanup and
   60-second survival passed; independent read-only cleanup passed too.
3. **Failed/crashed test `network-test-20261102-053735-661198`:** invoke the vehicle's native enable routine once before
   the independent sweep. It is inferred to enable the engine from its callers;
   it is **not proven to initialize audible output**. The reflected
   `CarAudioComponent::CarAIInitialised` handler at `0x19d38a0` invokes vehicle
   vtable `+0x268` for roles 4..6, excluding no-driver role 7. That method resolves
   to `0x8f72f0` and calls `0x2ac67a0`, updating flags `+0x9278/+0x924e` and native
   notifications. No role spoofing or local-car writes. Candidate fixture passed,
   but the game exited with `0xc0000005` during the live attempt. No READY proxy or
   completed pose was recorded. The crash report records ACCESS_VIOLATION_READ
   and stack `29a7a4a,29a287f,49183ef,779032,8a8672,...`. Read-only analysis
   identifies the top frame as a statement-vtable slot read during native
   `LiveryStripes` loading. Why the pointer is invalid and whether the enable
   call was reached remain unresolved. The stock-data preparation instructions
   match the published helper after RIP-relative relocation normalization.
   See [crash analysis](../diagnostics/presentation/engine-on-crash-20261102/read-only-analysis/analysis.md). Do not claim missing
   initialization was the cause of silence. The doubtful assumption is that a
   method used by roles4..6 is safe on role7. No more live tests of this route.
   Candidate binary/source and CrashReport.xml are quarantined under
   `diagnostics/presentation/engine-on-crash-20261102/`. The crash report copy is
   mode0600. No game files or saves were changed by the diagnostic tools.

`recordings/*presentation*cleanup*.json` independently verify that extra cars
are absent, CarModule vtable and application/physics instructions are original,
and the integrity callback is unchanged. Trial JSON `passed` remains false
where audio failed or presentation is unverified, even if automated checks pass.

## Explicit diagnostics, not normal multiplayer

The commands below are historical and now refuse to start. Resume only after
read-only crash analysis and an explicit new decision to test. Normal multiplayer
uses the restored published helper; presentation changes are not released.
The runner uses managed service `fh6-network-test`; never kill its native owner.
Each trial performs ordinary asynchronous unload and a 60-second survival watch.

```sh
python3 tools/run_network_test.py --background --seconds 30 --follow-player --presentation-reference
python3 tools/run_network_test.py --background --seconds 30 --car-id 342 --follow-player --presentation-sweep
```

The independent sweep cycles 1000..6000 RPM over eight seconds, steering
-0.3..+0.3 radians, and wheel phase at pi rad/s. Keep source throttle released
and hold the brake for sound comparisons. `--follow-player` is required for
these direct-source movement controls; presentation does not come from UDP.
`watch_presentation.py --pid PID --log TRIAL_LOG` records source/proxy RPM,
steering, phases, speeds, flag 9278 and raw audio-wrapper pointer read-only.
Start it immediately with the runner, before SPAWN_READY, to capture the trial.

Native functions and vtable entries are checked before installation. New code
stays in the third RX page: retained wheel/sweep blob 10564 <= 12288 bytes; command remains
960 bytes. The first callback page remains byte-identical to baseline SHA256
`ee71f469f9d1efd491b7ec162c0d2152ed9842ec6670457cab801c7a4d67c7ae`.
Post-quarantine fixture: `recordings/presentation-after-quarantine-fixture-20261102.log`
passes retained wheel/sweep ABI, source preservation, timing, invalid-data
cancellation and unload/restoration/allocation release. The rejected enable
function is absent from active source/blob. The published baseline was restored at that recovery stage. It has since
been replaced locally by the database-retain fix for a separately authorized
model-loading trial; presentation modes remain disabled.

## Engine-audio follow-up — offline prototype

Native initializer0x2ad10a0 explicitly skips no-driver role7. Creation and detailed
updates also consult a generation-based eligibility table. This explains why
RPM setters alone do not supply a complete audio path. Owner+98a8 is now traced
to horn events, not established engine-audio initialization.

A separate request-preparation/ownership prototype passes65 balanced lifetimes,
failure cleanup, weak-control lifetime and ASan/UBSan checks. It is not linked
into the client or called live. A read-only thread probe found multiple threads
sharing the completion executor; this does not prove serialization with unload.
A result-only bridge core also passes256 two-producer/cancel races and sanitizer
checks. The native callback adapter is now implemented: real copy/move/destruction
leases and guarded consumer attachment pass isolated Windows/PIC fixtures,
including128 delayed-callback cancellation cases. Actual request submission,
retained-car lifecycle binding and live cleanup-page guards remain unfinished;
no live sound trial is ready. See [callback integration](../diagnostics/presentation/audio-callback-integration-20261102/README.md).
See [audio evidence and next steps](../diagnostics/presentation/audio-role-review-20261102/README.md).
No new live sound trial ran; audible sound remains unverified.

## Remaining scope

Finish audible proxy-engine initialization, then replicate verified wheel,
steering and audio state with explicit peer/model identity and stale-state
cleanup. Existing pose/chat/customization protocols are unchanged for now.
Native map/minimap only was explicitly requested; no radar overlay is wanted.
Native map component/visibility symbols were located, but peer marker creation,
update and removal APIs are not established. NPC traffic/destruction stay later;
livery stays deferred. See PICKUP.md for the wider movement/jitter state.
