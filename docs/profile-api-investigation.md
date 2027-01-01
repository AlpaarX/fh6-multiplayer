# Profile lifecycle investigation and storage boundaries

Latest result (2026-11-06): real serialized-data loading is connected through
SaveManager a37f80 ->provider read ->a459f0 ->a3a270 ->a38210 ->profile stream
readers. The account-selection branch resolves to XUserAddAsync. A safe runtime
retire/load/restore adapter remains unimplemented. **Correction:** a03430's ready
branch sets ESI=2 at a03627 and returns2; it does not return the initial7. It
skips actual loading. Queued profile-unloaded event4 follows destruction, so it
cannot serve as a pre-destruction barrier. See the current exact call chains in
[session-profile-transition.md](session-profile-transition.md).

Updated 2026-11-06. Native runtime profile switching and the native economy
adapter remain **unimplemented**. The latest pass validated the already-running
supported game and read bounded executable code plus previously approved owner
metadata. No debugger, native call, game-state write, save-value read or active
profile database access was used.

## Verified observations


### Player stop caller search limits — 2026-11-06

`9fdda0` is CPlayer primary table64c4b08 slot170. Direct reference scan exported
zero matches. Broad virtual-slot scan refused after64 candidates, without
writing a report. A fixed bounded search for A03f80 followed within160 bytes by
slot170 returned three candidates; full exact-function captures distinguish:

- `4ad528` still uses the facade returned byA03f80. Facade64c5320+170 ->a01de0,
  not CPlayer9fdda0; it selects an indexed object.
- `8f2aa1` uses a different retained receiver `[r15+8]` and consumes a float
  return. Proximity to a facade getter does not establish CPlayer stop.
- `99ddf8` uses incoming secondary interface minus8, comparing owner+78e0 via
  `2aafa70` against a facade list. CPlayer receiver identity is not established.

No candidate is a verified player-stop initiator. Do not expand this into
manual native calls. The doubtful assumption is that getter proximity or a
matching virtual-slot number identifies the receiver. Private
profile-player-stop-index-20261106.json hashes3 reports /6,341 CODE bytes and
records the refusal. All33 capture/metadata/unwind tests pass; they validate
tooling, not hot switching. Runtime switching remains unimplemented.

### All-profile cleanup candidate classified as Benchmark Mode — 2026-11-06

The additional caller of all-profile retirement `9570b0` is `5252170`, reached
through `5244200`. Its UI callback chain is `7146fe8+10 ->52642b0 ->5236200`,
then confirmation `7146fb0+10 ->5262360 ->5244200`. Binding `525cdd0` selects
Main string hash `502df394`: **Benchmark Mode**. The same packaged EN.zip
Main.str maps `13047dac` to **Autodetect Results** and nearby action hashes to
Continue / Apply Suggested Preset / Continue with Preset. The indexed table has
410 entries at 0x98 and text base0xd68; this classification comes from exact
hash entries, not guessed neighboring literals.

Controller `5252170` destroys all profiles, clears native-user-service retained
state through virtual50, prepares a loading descriptor, invokes service virtuale8
and obtains its newly retained user through virtualf0. Virtuale8 is `32b6230`:
it calls `32aaf60` with a null backing argument; that factory installs distinct
primary table `6c677f0`. It then selects that replacement user, calls `955f70`,
notifies via `96e0b0` and performs `be1ca0` setup. This is a benchmark startup
route with a newly constructed user, not proof of preserving the signed-in Xbox
user through a runtime server-profile transition. Do not invoke it as a switch.

The UI update uses application-service wrappers `a37d10/a2e830`, forwarding
through receiver+30 virtual5f0/5f8; their receiver type/semantics are unresolved.
Descriptor builder `887d00` constructs/replaces receiver+728, not a demonstrated
reader drain. No native call, game input, heap-field expansion or game-state
write occurred. Private `profile-retirement-benchmark-index-20261106.json`
hashes16 reports /14,253 exported CODE bytes, plus a separate packaged-label
report. The next ownership target is CPlayer stop `9fdda0`, primary slot170;
a full executable direct-reference scan found no calls, so virtual receiver
identity must be established from actual callers. Absence of direct calls is
not absence of a route.

### Save manager, task wait and connected storage — 2026-11-06

The continuation identified the owned object at profile `+438`, constructed by
`a293b0`, and a separate persistence path. Thirteen initial reports (21,315
exported code bytes, including 256 scan-candidate bytes) are indexed privately in
`profile-persistence-index-20261106.json`. Later provider/initiator captures are
recorded separately. Capture, approved metadata and unwind checks pass (28 tests).
No native invocation, game input, patch or new heap-field observation occurred.

| Link | Code-established behavior | Remaining limit |
| --- | --- | --- |
| `92ca90 ->92cbc0 ->a3f220 ->a3f6d0` | Checks profile eligibility/ready flags, updates `Main/UpTime` in the root map, and dispatches to the object at profile `+438`. | Return values and flag names do not establish a full save barrier. |
| Constructor/request thread | `a293b0` records imported `GetCurrentThreadId` at receiver `+8`; `a3f6d0` compares that field with the current ID before work. | Thread identity must be recovered and work dispatched there; an arbitrary helper thread cannot substitute. |
| Request task | For true input `dl`, `a3f6d0` pumps `3529630/3529770` and imported `SwitchToThread` until retained task `+130` reports completion at task `+10`, then calls `a30680`, `a42c20`, `a350c0`. False input follows an asynchronous state path. | This task wait is distinct from storage completion and global reader/writer exclusion. Eligibility bitmask `a35e40` and deferred requests also matter. |
| Connected storage | `a42c20` has disk literal `Forza2::SaveManager::TrySaveToConnectedStorage`; it builds a payload with `a3a3c0`, dispatches through `2b1f9b0 ->2b1f810 ->2b1f6a0`, and the latter invokes provider virtual `+48`. | Concrete provider and complete operation ABI remain unresolved. |
| Result | Tables `64caf20/64caf58` slot `+10` point to `a45920/a45cd0`; both set receiver `+159` iff result status is 3. The async callback additionally clears `+158`. `a350c0` branches on `+159`; corresponding disk markers say `Save:Success`/`Save:Fail`. | A submitted operation or returned request bool cannot replace observed callback success. No live flags or save values were read. |

Operation constructor `9f9240 ->981b80` installs table `64b7058`. Its slot `+20`
is `994a40`: unless operation byte `+60` is already set, it promotes its retained
weak reference and dispatches provider virtual `+158` through operation `+18`.
An expired owner reaches a failure routine. Thus the operation's wait behavior
depends on the provider, rather than being an unconditional local wait loop.
Primary manager virtual `+100` returns the holder at manager `+168`; association
method `9fcdb0` (facade table `64c5320` slot `+90`) stores its retained third
argument into that field. The saved association instruction is assignment of
that argument, not necessarily clearing it. Direct reference scan found no direct
calls to `9fcdb0`; virtual callers remain a separate frontier.

Two verified game callers, `512e6d0` and `5160c20`, get the current profile through
`1e9a200`, select `+438`, and call `a3f220` with true `dl`, false `r8b` and an empty
callback holder. Their broader operations have not been classified; do not invoke
them as profile-switch APIs. A separate request scan returned 58 reference
candidates, requiring instruction/function validation before classification.

The profile's `92fbe0/+450` work task is distinct from the save manager operation.
`927a60` opens the static `GAME:\\Media\\ProfileSchema\\ForzaProfile.sch` schema;
it is not itself a persisted-save loader. The prior retained-work service global
`aaf29f8` is now linked to factory `91d390`, table `64a8b60`, slot `+38 ->299b230`.
That method removes retained descriptors under lock and conditionally interacts
with a queue for state `0xa`; helper `2705a40` is only a counter decrement. General
save waiting is not established for that path.

Next evidence must join provider completion and request eligibility to native
save/quiesce/unload/select/load/recovery ordering, including autosave, garage and
current-car consumers. These findings do not yet authorize callable switching.

Provider continuation: 22 further private reports export 28,546 bytes, indexed
in `profile-storage-provider-index-20261106.json`. Factory `2b39ec0` conditionally
constructs table `6bb5c90`; its slot `+48` (`2b646b0`) has `SaveAsync` log text,
and slot `+158` (`2b65ca0`) has `BlockUntilWaitableListenerCompleted` text. This
wait checks `2b23020`, polls listener virtual `+18`, drives provider virtual `+d0`
and sleeps 10 milliseconds. Its elapsed-time threshold emits diagnostics and
continues polling; this is not a proved deadline/cancellation boundary. Listener
`64b7058+18 ->9aa250` returns byte `+60`.

Base user constructor `32b3140` installs `6c68620`; derived constructor `32a9b20`
replaces that with `6c67430`. Both tables' `+1d8` point to `32b7060`, selecting
user `+c0` only if provider virtual `+120` accepts it, otherwise `+d0`. Base
selection `32b7a10` builds primary through `2b39ec0` and fallback through
`2b39c10`; derived selection `32ac580` ends by tail-calling the base. Runtime
provider choice has not been read or independently verified. Destruction removes
both provider registrations through `2b3e8a0` and releases retained objects;
that vector removal is not save completion.

Two classification corrections matter for later callers: `91c540` processes a
reward batch rather than a periodic tick; `a32a60` calls schema/default setup
`91d560` before issuing a forced request. Neither is a safe generic flush API.

User reports no Change profile or Sign out menu option. A fresh fixed capture
of `a06c80` still contains invalid instructions at its expected x64 entry (code
SHA-256 `3cedd86d5fea7cf968da1aa0664832720c6ed32ce89e9447893e2074f5a3e512`).
Its implementation and restoration effects remain unverified. Reading more
neighboring code cannot stand in for a genuine native load/unload observation.
No debugger, exception interception, restart, callback invocation or state write
was performed to force that observation.

### Transitive cleanup and owner stop — 2026-11-06

Following the notification analysis below, five further fixed plans exported
**2,387 code bytes**, recorded separately in private
`profile-unregister-cleanup-index-20261106.json`. No native functions were called.

`16a7c00` forwards through its receiver `+8` to `1635030`, which removes a
registry entry through `1620170` and forwards the interface to `1634550`.
`2adeda0` has conditional linked-owner operations, including a virtual call with
argument 2 and retained-object cleanup; its wider state semantics are unproved.
`299bb50` uses `2aafa60` (reads the linked owner field `+78d8` in game code),
optionally invokes virtual `+258` with an empty holder and routes a null link to
`2acbee0`; the latter assigns `+78d8` and tail-dispatches virtual `+318`. Only the
instructions were read, never the actual linked object or its profile values.

The constructed manager component's table `64c73d0` points its cleanup gate to
`1714660`: that code returns a byte from the object at receiver `+10`, offset
`+2b8`. Its meaning is not established. It is not an observed completion barrier.

A separate, more relevant code path is now linked from the previously captured
manager stop method `9fdda0`. Manager primary virtual `+150` selects adapter
`+190`'s secondary interface at `+18`; constructor `916900` installs secondary
table `64ad030`. Its slot `+2b8` points to captured `2a1acb0`:

1. If the retained holder at secondary receiver `+8`, then `+290`, is non-empty,
   it calls `4912620`.
2. It initializes an empty local holder with `4910fe0` and dispatches secondary
   virtual `+238`, passing that holder, true and numeric value 5.
3. That slot is `92f070`, which calls `2a2d750` and copies the retained holder
   into another holder through `89eeb0`.

`2a2d750` calls `4912620` for an existing retained holder, assigns the supplied
holder, then only invokes `491b960` with the numeric value when the supplied
boolean is true **and the resulting holder is non-empty**. Thus value 5 must not
be described as an unconditionally submitted operation or a proved save command.
`4912620` copies a holder via `89b850` and calls virtual `+38` of the service from
global `aaf29f8`. That service's concrete implementation/thread contract remains
unidentified; the provisional `task_wait_candidate` label is not wait proof.
`4472f0`, used on a local subobject afterward, is wide-string storage cleanup,
not evidence of waiting for native work. Adapter destructor `919d50` releases
owned structures and invokes base destructors; it does not by itself establish
that the game-level writer was saved and quiesced first.

The next decisive evidence is the concrete `aaf29f8` service virtual `+38`,
`491b960` semantics and the game-level callers/order of manager `9fdda0` relative
to saving and facade removal. Preserve existing ownership limits: no calls to
these candidates and no reads of new heap fields merely to resolve their types.
Notification consumers are now traced, while native save completion,
autosave/garage/current-car exclusion and Xbox restore remain unverified.

### Removal notification consumers — 2026-11-06

Continuation revalidated the already-running supported game before every bounded
capture/scan. Twelve fixed captures exported **22,315 code bytes**; four named
scans exported another **2,048 bytes** of candidate windows. Reports and hashes
are preserved in the separate owner-private
`profile-notification-index-20261106.json` alongside the earlier indexes. No
native calls, game input, patches, save/profile-value reads or game-state writes
were performed. Source-only research changes do not refresh release receipts.

The removal queue and two concrete listener registrations can now be linked:

| Chain | Evidence | Consequence |
| --- | --- | --- |
| Enqueue -> pump | Disk service object `8f83580` points to table `6c96d18`: slot `+20` -> captured `3526300`, slot `+10` -> `3526b60`. Enqueue retains payload references and appends a 56-byte node under the `+50` lock into one of two queue pairs. Pump swaps the index under that lock, delivers the previous queues, then clears their retained nodes. | This is queued delivery, not synchronous listener completion when removal returns. The actual caller/thread driving the pump remains unidentified. Static table linkage is not a runtime table-pointer observation. |
| Pump -> listener | `3526b60` -> `3524a20` selects registrations by category/event, locks a retained listener and invokes its callable. `353adb0` constructs a listener wrapper; `353cd30` forwards category, event and payload to receiver virtual `+8`. | Category/event and receiver ABI are code-established for this path; unrelated profile owners/readers are not thereby drained. |
| Manager-service listener | Factory `eb9b20` allocates `0x120`, calls `2ccdd20`, and stores the result in `a8b2588`. Constructor installs table `6bf1398`; its slot `+8` is `2ce4710`. Startup path `eb19c0` loads that same global and calls `2ce2ac0`, which registers receiver for category 3/event 2. | The captured `2ce4710` category-3 branch handles event 3/4 and skips event 2. This concrete registration does not provide a removal-time save/drain callback. |
| Other concrete listener | `4b0b2c0` installs member table `6fbec30` at owner `+28` and registers that member for category 3/event 2. Table slot `+8` -> captured leaf `4b143e0`. Destructor `4b0bda0` unregisters the same pair/member. | Its matching branch only sets receiver byte `+191` to 1 and returns false. That flag is not evidence of save completion or garage/current-car release; the owner's broader role remains unclassified. |
| Refcount pruning and unregister | Saved manager code `6cdc20` returns manager DWORD `+128`, used by primary slot `+20` in the `a07390` prune test; prior increment/decrement code establishes the manager reference count. Notification slot `+20` separately returns its `+8` count. `2ce4470` removes manager membership, publishes events, calls component cleanup `2cd3250`, conditionally calls `2adeda0`, then routes a linked owner through `299bb50`. | A prune condition of one is a reference-count condition, not a proof that every raw/profile/car reader has drained. Unregister's transitive cleanup and its ordering with saving still require tracing. |

The facade's own constructor `9f99c0` registers member `+10` for category 1/event
0. Its callback `a06290` checks that pair and a payload field before routing work
through `9f7eb0`. This listener is not the category-3/event-2 removal consumer.

To locate concrete registrations, `profile_removal_subscriptions` searches only
fixed category-3/event-2 immediate argument byte patterns in declared executable
code. It keeps the existing 30-second scan, 64-candidate and bounded-export limits;
it accepts no arbitrary pattern/address. The streaming regression now covers a
pattern crossing a 1-MiB chunk boundary and a wrong-category negative case. All
**27 tests pass**. These are byte candidates, never instruction/registration proof.

Ten candidate windows were reviewed against registered function groups. Seven
contain the immediate pair: three facade senders (`a045a0`, `a07580`, `a07c40`),
the manager registration/unregistration and the other listener's registration/
unregistration (seven immediate-pair sites total). Three further windows match
across intervening calls/argument changes and are rejected. The two additional
facade senders have full code captures. Different encodings, dynamic arguments,
protected code and other paths prevent an exhaustive-consumer claim.

The targeted pump xref scan found no supported direct/address-reference patterns;
its virtual entry remains established from static service metadata. A facade-table
scan found constructor/destructor references, and the removal-owner scan located
startup and destructor callers used in the chains above. No game transition was
observed and native profile switching remains unavailable.

Next: trace the cleanup behind `2adeda0`, `2cd3250` and `299bb50` against the
game-level writer/autosave and garage/current-car ownership contracts. Identify
the real notification-pump caller/thread and the native save-completion boundary.
Do not treat the now-resolved notification mechanism as permission to call the
facade removal path or implement switching without those contracts.

### Facade removal continuation — 2026-11-06

Fresh inventory found a different game process; its exact supported identity was
revalidated before capture. Five fixed plans exported **10,388 executable-code
bytes**; one successful named xref scan exported another 128-byte window. Evidence
and the separate `profile-continuation-index-20261106.json` remain owner-private
under `diagnostics/native-runtime-20261104/`. No native call, patch, game input,
profile value read or state change was performed.

The first capture refused because `92aee0..92b124` crosses a mapping boundary.
The reader now verifies every segment of contiguous executable windows, retaining
the existing file/anonymous-code identity and runtime-anchor policy. A regression
fixture accepts valid split mappings and rejects gaps, overlaps, non-executable
segments and foreign backing before opening memory. All **27** code-capture,
metadata-observer and unwind tests pass; the real bounded capture now succeeds.

| Reviewed code | Established behavior | Interpretation boundary |
| --- | --- | --- |
| `9299e0..92a225`, `92a230`, `92aee0..92b124` | Compares and updates multiple values and publishes change events; `92a230` clears receiver byte `+98`; `92aee0` tests event predicates, sets `+98` on some branches and emits other notifications. | These are state/change-handling paths. No global save barrier was established. |
| `163af40..163b106` | Dispatches change notifications through retained observers or a deferred path. | Observer notification is not evidence that all save/profile readers have drained. |
| `97cc40..97cdc4` | Promotes a weak retained state when possible, invokes its callback, sets completion byte `+60`, then releases references. | Callback-state completion does not establish profile-wide quiescence. |
| Facade slot `+30`: `a07b50` -> `a07ac0..a07b4b` -> `a07c40..a07e07` | Clears a matching selection record flag when applicable, retains the manager in a notification object, erases it from facade lists `+78` and `+88`, conditionally removes its secondary interface from a registry, calls facade slot `+a0`, unregisters through `2ce4470`, submits a retained notification through the scheduler and calls facade slot `+120`. | This is a concrete removal route, not a verified safe transition API. Dropped list membership does not imply immediate manager destruction, and scheduler submission does not imply notification consumption. |
| `a079e0`, `a07a50`, `a07390` | Erase list nodes and release their stored references; `a07a50` handles facade list `+98`; `a07390` conditionally locks `+c0`, visits the tree at `+b0`, and prunes entries whose stored object's virtual `+20` returns 1. | Tree pruning and reference release do not prove save completion, garage/current-car release or native generations. |

The supported disk facade table `64c5320` links slot `+a0` to `a07a50` and
slot `+120` to `a07390`; the captured code is coherent with those list operations.
The report's early provisional `facade_delete_a0a880` label does **not** establish
a destructor: its captured body handles its second argument and an external
registry. The current capture label is neutral. Facade `9fc380`/`9fcdb0` also
show manager selection/setup and retained scheduler notifications; their wider
session semantics remain unproved.

A broad `profile_service_root` scan hit the unchanged 64-candidate limit and
produced no report. No limit was increased and no partial output was treated as
complete. The narrower `profile_facade_remove_tail` scan completed and found
only the known direct jump at `a07b46` within supported reference encodings;
indirect entry callers remain unresolved.

Fresh 3-second metadata observation: seven samples, ready/map present, stable
opaque owner label and no pending task at the approved field. This observes the
parked state only. Current research-tool edits are newer than preview.7 source
receipts; packages remain unchanged and no gameplay acceptance was attested.

Next: identify the consumer of removal-notification type/table `64b03a8`, its
ordering relative to save completion and the owner-thread context. Trace the
conditional registry removal `16a7c00` and unregister `2ce4470` from exact
registered code groups. Resolve how initiating callers reach facade slot `+30`
and whether earlier/later callbacks exclude autosave, garage and current-car
readers. Do not call the removal route based only on its list/reference behavior.

### Parked-Solo continuation — 2026-11-05

After the user parked in Solo, fresh inventory found one candidate process and
the capture tool validated its process start identity, supported executable hash,
loaded headers, mappings and runtime anchors. Four fixed plans exported **4,513
code bytes** in total. Reports remain owner-private under
`diagnostics/native-runtime-20261104/*20261105.json`; the new
`profile-continuation-index-20261105.json` records their hashes separately from
the preserved historical stop index. A PID is not reusable without revalidation.

| New code evidence | Finding | Limit |
| --- | --- | --- |
| Secondary targets `177f780` / `177f650` | Read receiver `+100`; compare/update a DWORD at the selected block `+78` or byte at `+58`, respectively; changed values tail-dispatch to `163af40`. | These bodies are state mutators, not the primary `9ff020` profile-pointer cleanup. The tail target and lifecycle meaning remain unverified. |
| Load callback `a0b7c0` -> `9fb650..9fb7b2` | Loads callback status from the pointed byte. Status 3 with a non-null profile and profile state `+3b8 == 2` calls `a06940(manager, 2)` then `a06c80(manager, 2, retained-state)`. Other status/state branches dispatch `97cc40`, except the status-3/null-profile branch skips it. Tail clears manager `+130` / `+138` and releases retained references. | Code proves this conditional completion/cleanup path; status names, cancellation semantics, thread contract and safe profile-owner lifetime remain unproved. |
| `a06940..a06c74` | Result 2 gates profile lookups, including an instruction-built `Main/XP` key, and forwards values through a component's virtual methods. | Only code was read, not XP or profile values. This is no verified reward/purchase action or durable authoritative transaction. |
| `a06c80..a06dc4` | Current runtime bytes fail coherent entry disassembly and differ from disk. | Semantics remain unknown. Do not execute, patch, or infer notification behavior from its provisional plan label. |
| Owner/control paths | Secondary `a06670` adjusts receiver by -8, calls `92aee0`, `2ce4fa0`, base `177ea10` / `177ea30` and conditional event publication. `a06230` / `a06240` route through secondary receiver `+188` to `9299e0` / `92a230`. `a087f0` -> `9fda10` uses manager `+170` and locked holders `+268` / `+2b8`. | These are tracing leads, not proven autosave/garage/current-car barriers or a safe switching entry. |

The named `profile_reset` scan read 104,443,107 declared executable bytes and
found **zero matching direct call/jump or supported address-reference patterns**
to `9ff020`. Its primary-table pointer remains established; indirect dispatch,
unhandled reference encodings and runtime transformation prevent an absence claim.

A fresh 3-second metadata observation produced 7 samples: stable opaque owner
label, profile/map present, ready true, and no pending task at the observed field.
This does not establish global writer/reader quiescence or a native generation.
No switch, sign-out or manual gameplay acceptance was attempted. All 26 existing
code-capture, metadata-observer and unwind tests pass after the new fixed plans.

Next code frontier: establish indirect primary reset dispatch and its owner/thread
contract; trace `9299e0`, `92a230`, `92aee0`, `163af40` and fallback `97cc40` from
exact unwind groups before extending fixed capture plans. Resolve the unreadable
`a06c80` path through additional evidence without calling it. Native save,
autosave exclusion, garage/current-car readers and Xbox restore remain gates.

### Offline continuation — 2026-11-05

Fresh process inventory returned no candidate game PIDs and
`memory_opened: false`. Investigation continued against saved code captures;
no game was started and no native call or game-state write was performed.

The manager-method capture from 2026-11-04 contains 6,678 code bytes in 70
windows. Its SHA-256 matches the private stop-time index
(`30dc4c3f98613d33d96b8b25f22b4a112b737a6a49467821ee00a26d0653f2d4`).
All 28 `method_*` windows match exact registered unwind groups in the supported
executable, with no additional chained fragments. Linear disassembly from those
entries establishes the following instruction paths, not safe callable APIs:

| Path | Established behavior | Remaining boundary |
| --- | --- | --- |
| `9ff020..9ff071` | For non-null manager fields `+178` and `+180`, calls the object's virtual slot 0 with `edx=1`, then clears each pointer. Primary manager table `64c4b08` slot `+128` points here on disk. | This is destructive cleanup, not a proved save/quiesce protocol. Required thread and outgoing reader/writer exclusion remain unknown. |
| `a03430..a03881` | Allocates/constructs the `+178` profile when absent; checks profile ready byte `+88`; selects synchronous `9246c0` or retained asynchronous `91af80`; calls `a06940` and `a06c80` with the result on the relevant branches. | Readiness is checked, but rollback, cancellation and the callback completion contract remain unproved. |
| `a09f30..a09faf` | Dispatches slots `+118` then `+128` through the vtable at receiver `+8`, then sends a notification through `215d310`. The leaf at `a09fb0` also dispatches secondary slot `+128`. | Event meaning and callers remain unproved. These are secondary-table calls, not primary slot `+128`. |

Saved constructor code at `9f7030` and `9f78e0` installs primary table
`64c4b08` at manager `+0` and secondary table `64c4d78` at manager `+8`.
The supported disk secondary table points slot `+118` to `177f780` and slot
`+128` to `177f650`. Neither target has a registered unwind entry. Their runtime
instructions are not in the reviewed capture; do not infer that the event path
calls `9ff020` merely because its slot offset is also `+128`.

The new fixed `profile_transition_dispatch` capture plan requests **1,619 code
bytes**: 64-byte contexts at each secondary target, plus complete registered
groups `a06940..a06c74`, `a06c80..a06dc4` and `9f9240..9f939b`. The contexts do
not establish leaf-function bounds. After fresh game identity validation, use
the existing capture CLI with `--plan profile_transition_dispatch` and a new
owner-private output path. First resolve those secondary targets and the load
completion path; then trace callers and autosave/garage/current-car barriers.
Do not call cleanup or enable switching from these findings.

This is a tooling/research change after the reviewed preview.7 source receipts.
Existing candidate packages are unchanged; refresh matching release checks before
packaging changed source. Live gameplay acceptance remains paused and pending.

| Evidence | Observation | Limit |
| --- | --- | --- |
| Supported game file | SHA-256 `b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5`, PE image base `0x140000000` | File identity alone does not make protected disk instructions a callable runtime path. |
| PE imports and bounded thunk disassembly | `PFGameSaveFilesUninitializeAsync`: IAT RVA `0x639d008`, jump thunk RVA `0x5e0e35c`; result: IAT `0x639d000`, thunk `0x5e0e362` | These prove SDK imports, not game profile/garage unload or safe runtime reinitialization. |
| Upload imports | `PFGameSaveFilesUploadWithUiAsync`: IAT `0x639d038`, thunk `0x5e0e338`; result: IAT `0x639d030`, thunk `0x5e0e33e` | Async save completion, autosave exclusion, and all outgoing readers still need native caller tracing. |
| Existing runtime caller captures | `diagnostics/profile-initialize-caller.asm` contains call bytes `e8 7e d0 27 03` at RVA `0x2b91297`; the disk bytes there are `63 99 41 16 e4`. Add-user capture at `0x2b7fdb3` has `e8 68 e5 28 03`, while disk has `15 85 90 f3 f8`. | These code regions differ between the saved runtime capture and the protected/transformed file. Disk xref scanning cannot establish the missing runtime lifecycle. |
| Metadata capture | `economy-native-metadata.json` identifies Main/Credits kind 17, Level kind 3, TotalXP kind 4; prior string-reference candidates remain explicitly unverified. | Field existence/types do not establish setters, transaction semantics, or garage ownership. |

The import facts were read with the local PE import parser and bounded
`llvm-objdump` output. A byte-pattern scan of disk `.text` found the named jump
thunks but no verified direct caller chain for shutdown/upload. This is not proof
that the functions are unused: transformed code and indirect references make
that inference invalid. No full binary or process-memory dump was produced.

A read-only `/proc` command-name inventory found no running process whose argv
basename was `forzahorizon6.exe`; therefore no live process/module identity could
be verified for a narrowly scoped runtime code read. No `/proc/PID/mem` was opened.
A new game was not started to work around that prerequisite.

## Fixed code capture continuation

The current process-argument inventory was repeated with the new bounded tool:
`python3 tools/capture_profile_code.py inventory` returned no candidate game PIDs
and `memory_opened: false`. The supported disk executable's SHA-256, PE machine,
timestamp, image size/base and executable-section membership of all capture
windows were independently rechecked. No live process memory was opened.

Saved initialization assembly establishes a direct call at RVA `0x2b91297` to
the initialize thunk `0x5e0e31a`. The receiver's `+0x88` object and virtual
`+0x130` call participate in the preceding startup branch. Add-user assembly
loads the user-handle global at RVA `0xa89f5f0` before its `0x5e0e320` thunk call.
These are code-level startup observations, not identified native profile owners,
thread contracts, autosave barriers, completed async unload, or a reusable reload
path. Existing saved windows contain no verified complete shutdown/restore chain.

`tools/capture_profile_code.py` now provides a narrowly scoped next evidence step:

```sh
python3 tools/capture_profile_code.py inventory
python3 tools/capture_profile_code.py capture --pid GAME_PID --game ../game/forzahorizon6.exe --output /private/new-profile-code.json
```

The second command requires an already-running supported game and a new output
path in an existing private directory. It does not start the game, call native
functions, attach a debugger, suspend threads, modify memory or read profile
objects. It accepts no arbitrary address/range option. Four fixed executable
windows total **736 code bytes**: initialize/add-user/folder startup callers and
save-SDK jump thunks (including upload/uninitialize thunks). Bounded PE headers
are additionally read only to verify identity and are not included in the report.

Before opening `/proc/PID/mem` read-only, it verifies the exact disk digest,
game argv basename, stable process start time, loaded file inode/device mapping,
and executable permissions for every code window. Loaded PE identity must match
the supported disk headers. Identity and mappings are rechecked while reading;
process replacement, mismatched/anonymous mappings, changed headers, short reads
and unreadable memory refuse capture. There is no unsafe override. Some protected
runtime mappings may be anonymous; that refusal is an investigation result,
not permission to skip mapping verification.

The new-path report is created mode 0600 and contains only fixed code-window
names/RVAs, bytes/hashes, executable hash and capture time. Paths, arguments,
tokens, profile fields, IAT values and arbitrary memory are omitted. Keep code
captures local as research evidence; they do not prove that a native transition
was performed. Capture of the known startup windows alone cannot discover an
unobserved unload/reload chain or certify its object ownership.

Seven synthetic tests cover exact fixed code reads, read-only handles,
pre-memory identity/mapping refusal, PID replacement, loaded-header changes,
short reads/non-code ranges, private output exclusivity and bounded errors:

```sh
python3 -m unittest tests.test_profile_code_capture -v
```

**Blocking prerequisite:** an already-running supported game is required for
fresh runtime code evidence. The game-level save/quiesce/unload/reload/restore
ownership and native XP/garage/reward APIs remain unverified. No runtime adapter
or economy bridge was enabled by this tooling.

## Required next native evidence

1. With an already-running supported game, verify its process/module identity,
   then capture only decrypted code around the shutdown/upload import callers.
   Do not capture profile values, tokens, or unrelated process memory.
2. Trace the game-level owner of the loaded profile, garage, autosave writer,
   and current car. A provider `UninitializeAsync` completion is insufficient
   unless their leases/readers have also drained.
3. Establish the actual save/quiesce, unload, provider selection, deserialize,
   readiness, and Xbox restore paths, with thread/ABI and generation checks.
   Compare a genuine user-operated sign-out/sign-in lifecycle before proposing
   a callable runtime transition.
4. Recover verified native XP/garage/purchase/reward APIs, not just the existing
   credit accessor. Bind approved economic receipts to idempotent native actions.
5. Exercise failure/cancellation at every boundary in isolated fixtures and
   user-driven live checks before enabling Xbox -> server -> Xbox switching.

No guessed native call, folder redirection, credits-only bridge, or modeled
coordinator was added. Normal startup remains Xbox. The complete requirements
remain in [the transition contract](session-profile-transition.md).

## Completed backend work

Canonical optional service implementations now live in
`server/services/profiles.py` and `server/services/economy.py`. Existing
`tools/profile_server.py` and `tools/economy_store.py` preserve their imports and
CLI entry points. The profile service defaults still resolve to the workspace's
`lan-room.json` and `launcher-state/profiles.sqlite3`, not a relocated subfolder.
The standalone gameplay server does not automatically start or enable this service.

`server/services/migrations.py` introduces component version 1 for `profiles` and
`economy`. Under one `BEGIN IMMEDIATE` transaction it validates known legacy
schema declarations, creates missing initial component tables, and records
`fh6_schema_versions`. Existing snapshots, balances, inventory, rewards, and
receipts are not copied, replaced, or reset. Schema comparison preserves SQL token
boundaries; a renamed column or view cannot masquerade as a managed table.

Unknown/future component versions, malformed metadata, changed known table
schemas, and incomplete already-versioned components are refused before WAL
selection or schema changes. Failed DDL rolls back together with version rows.
Version 1 is the first data-preserving create/adopt step; future schema changes
need their own reviewed numbered migration and backup/rollback compatibility.
Stop the optional service and take a consistent backup before deploying updates;
concurrent mixed-version service binaries are not a supported upgrade mechanism.

The current HTTP profile/economy identity remains its legacy persistent
room/capability binding. Protocol-2 gameplay authentication is separate. Its
random per-process inner room and assigned slots must not become persistence
identities. A future integration needs a stable authenticated server/player
mapping and explicit migration rules; this pass performs no identity conversion
and does not import Xbox or client snapshots into the authoritative ledger.

## Verification

```sh
python3 -m unittest tests.test_storage_migrations tests.test_profile_server tests.test_economy -v
```

The new tests use only temporary databases: frozen pre-metadata schemas with
existing rows/receipts, malformed/future metadata, SQL token/view aliases,
transaction failure injection, concurrent initialization, and new-path SQLite
backup/restore. Existing HTTP transaction, receipt retry, double-spend, room/player
separation, and snapshot validation tests remain in force. Passing these checks
establishes backend migration behavior, not native profile switching.
