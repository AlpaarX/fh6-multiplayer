# Runtime server-profile transition

**2026-11-06 direction change:** whole-profile replacement is now an optional
implementation alternative. The user selected authoritative server-account
progress and requires the existing pause-header name/balance to show that
account. See [the active server-account/UI direction](server-economy.md).
The A -> A experiment and lifecycle investigation below are deferred; they are
not prerequisites for read-only server UI presentation. Their unproved native
ownership contracts still matter if profile/garage mutations are later used.

Status: **not implemented; no runtime save/unload/load adapter is verified.**
This document specifies the required behavior and investigation gates. It is not
an executable adapter, and its phase names are not claims that the game supports
those operations. Normal startup and Solo continue to use the Xbox profile.

## Evidence available today

### Feasibility experiment: disposable A -> A — 2026-11-06

**Decision: defined, not runnable yet; outcome NOT TESTED.** The next milestone
is one genuine gameplay-profile reload, not implementation of server switching.
Do not expand unrelated call graphs while this experiment's entry point is
unidentified. Missing evidence below is not proof that reloading is impossible.

Use a dedicated disposable save context A with known fixture progress, separate
from the user's Xbox save and server production data. Start in usable gameplay
on A, then request A again through an identified native lifecycle. Keep the same
process and signed-in user. The user operates game input. This specification
does not activate a provider, change a save folder or invoke native code.

All five acceptance conditions must pass in one recorded run:

1. **Real retirement:** native lifecycle evidence shows outgoing profile readers
   and writers released or excluded before replacement. A parked car, reference
   count, facade removal or queued notification alone does not pass.
2. **Real load:** a new profile generation is established and fixture A's stored
   payload is deserialized. Capture object lifetime/generation as well as load
   completion: an address may be reused. The ready+88 skip/return2 is a failure
   to reload, even if a loaded notification follows.
3. **Identity and context:** process and signed-in user remain the same; provider
   audit evidence identifies A for both the read and subsequent write. Benchmark
   user replacement, restart and account selection do not pass.
4. **Usable gameplay and persistence:** fixture progress appears correctly;
   garage/current-car access and normal driving work; one ordinary fixture-only
   change reaches native save success and is independently visible in A's
   storage. Do not use Xbox save data or injected rewards as the fixture.
5. **Clean completion:** outgoing-generation callbacks cannot update the new
   generation; no unresolved native operation, ownership error, crash or hang
   remains. Missing observations make the result inconclusive, not a pass.

The exact missing evidence, in dependency order:

| Gate | Evidence available | Evidence needed before running |
| --- | --- | --- |
| 1. Lifecycle entry and execution contract | SignIn ->9632a0 ->CPlayer+110/a03430 loads a profile; normal SignIn skips an existing primary player. Benchmark replacement is classified separately. | One genuine post-gameplay reload initiator, with concrete receiver, arguments, owning thread and reentry conditions. No such initiator is verified. This is the first blocker. |
| 2. Save and outgoing-owner exclusion | SaveManager records a thread, waits for a request task and receives storage status; unloaded event4 is queued after destruction. | That initiator's ordering of durable save completion, autosave exclusion and garage/current-car/other reader retirement before profile destruction. No ordering barrier is verified. |
| 3. Disposable context and observations | a36db0 chooses a provider from native-user context; a37f80 submits a real payload read. | An isolated A fixture with verified read/write routing, plus a bounded observation plan for user identity, owner lifetime/generation and actual provider completion. Current live provider/context selection is unobserved. |
| 4. Completion and gameplay reentry | a459f0 ->a3a270 ->a38210 reaches serialized stream readers. | The genuine controller's completion ownership and reentry sequence, including exclusion of stale callbacks. A deserializer or notification alone does not prove gameplay readiness. |
| 5. Failure recovery | Required behavior is specified; no tested restoration route exists. | A documented way to contain failure within the disposable fixture and recover it without touching Xbox data or issuing a second guessed cleanup/load call. Any destructive recovery needs confirmation. |

Record entry/exit observations and the five results in the same private run
report. Record **FAIL** for an observed violated condition and **INCONCLUSIVE**
for a missing observation; never infer PASS from tooling tests. If ownership or
storage routing becomes uncertain, end the experiment without another guessed
native call. Do not run A -> B -> A until A -> A passes; Xbox -> server -> Xbox
remains a later milestone.

**Gate1 review completed:** the reviewed SignIn entry paths do not qualify for
this experiment; see the decision below. A candidate address or another
slot-proximity scan is not enough to clear that gate.

#### SignIn gate1 decision — 2026-11-06

**NOT CLEARED.** Reject these reviewed entry paths for same-user A -> A; retain
their load ABI as supporting evidence. This is not a finding that all runtime
reload routes are impossible or that SignIn is exclusively startup-only.

| Reviewed entry | Exact saved-code evidence | Decision |
| --- | --- | --- |
| Normal action5239b00 | 5239c8c obtains facade; virtual70 returns primary player. 5239c9d tests it; non-null branches at5239ca0 to5239c7f/524f8d0, bypassing account-selection installer4e715e0 at5239eb4. | Existing-player entry skips the loading flow; not a post-gameplay reload request. |
| Config+31481 alternate | 5239b5c destroys all profiles; 5239b84 invokes native-user-service virtuale8. Captured concrete implementation32b6230 passes RDX=0 to32aaf60, which installs replacement user table6c677f0; virtualf0 returns that new retained user for initialization955f70. | Newly linked to the same null-backed user factory as Benchmark Mode. Does not preserve the current native user and cannot clear same-user gate1. The config flag's name remains unknown; do not toggle it. |
| Queued finalize | 4e942b0 requires pending59c, ec7970=true and retained user5a0, then calls4e7f050 ->4ea3920. ec7970 checks another owner's byte2d1 behind retained state; its semantic name is unresolved. | Account-flow gating is verified; gameplay retirement, safe reentry and thread contract are not. Calling finalize directly would bypass unproved prerequisites. |

The alternate-route conclusion cross-references existing captures; no new live
service table-pointer observation was made. Seven saved reports' window hashes
and four exact instruction sequences were checked and recorded in private
profile-signin-gate1-review-20261106.json. No new game-memory reads, native calls,
input, provider activation or game-state changes occurred during this review.

**Next bounded action:** inventory existing evidence for a distinct gameplay
session teardown/reentry request. Accept a new candidate only when its typed
receiver and genuine trigger are established; otherwise report gate1 unresolved
instead of resuming generic slot scans. Later gates remain untouched.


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

### Selected feasibility route — 2026-11-06

Investigate the **game-level controller that invokes CPlayer virtual `+110`**.
Supported disk table `64c4b08` resolves that slot to captured `a03430`. This is
the selected loading route. The controller and its account-sign-in caller are now
identified below; reuse for a gameplay-profile switch remains unverified.

The captured entry allocates profile `+178` when absent. If that profile already
has ready byte `+88`, it skips the loading branch and sets ESI=2 at `a03627` and returns numeric result2
after notification handling. The initial ESI=7 is overridden; earlier analysis
that attributed result7 to this ready branch was incorrect. The exact result enum is unknown. Otherwise it
passes the manager into synchronous `9246c0`, or builds retained completion state
and invokes asynchronous `91af80`. These are stronger gameplay-profile evidence
than the provider's startup initialize/shutdown exports, but do not establish
reuse after gameplay or a way to choose server storage.

The existing `9ff020` cleanup and facade removal functions are observations to
compare with a controller's actual sequence. Do not manually combine cleanup
and load calls into an invented transition. SaveManager `a3f220` is a supporting
save path, not the transition controller. Account association `9fcdb0` is also
not proof of profile-only switching: it retains a native user into manager `+168`.

Use these decision criteria to classify the selected route:

| Classification | Evidence required |
| --- | --- |
| Startup-only loading | The identified initiating controller only establishes a new session/owner; no supported post-gameplay reentry has been demonstrated. Absence of a menu or direct xref alone does not prove this classification. |
| Account-change loading | The observed unload/load sequence depends on signing out/replacing the native account/user. That would establish account switching, not the required same-player server-profile transition. |
| Runtime profile reload | One game process and signed-in player remain active while a verified controller drains outgoing owners, loads a new profile generation from the selected storage context, and returns to usable gameplay. |

The smallest discriminating experiment is staged and **not authorized for live
invocation merely by writing this plan**:

1. In an isolated disposable profile A, exercise the identified native controller
   through its genuine initiating path to reload A in the same process and for
   the same signed-in player. Observe owner retirement, native completion and
   gameplay readiness. A restart, account change, unchanged ready object or
   provider-only reset does not pass.
2. If that passes, exercise the same route A -> disposable B -> A. Use distinct
   known fixture progress, provider audit logs and gameplay readback to establish
   which context was loaded and that later writes stay in that context. Retain
   the original context until restoration and callbacks complete. No Xbox-save
   copy, live-folder repointing or reward injection is needed for this proof.
3. A load/storage failure must preserve the previous context or use the verified
   restoration route. If ownership becomes uncertain, stop; do not issue a
   second guessed unload/load to recover.

Before running either stage, recover the actual controller/caller, its thread and
argument ownership, outgoing reader/writer exclusion, storage-selection mechanism
and failure/recovery behavior. Current code and parked metadata do not satisfy
those prerequisites. Existing capture tests validate research tooling only.

**Historical investigation target, now superseded by the feasibility gates above:**
identify the initiating caller of manager virtual
`+110` and classify its preceding lifecycle steps. Follow only dependencies that
answer that question; save/reward/provider internals are deferred unless that
caller makes them necessary. The unreadable `a06c80` remains an uncertainty,
not a proof that the selected route cannot work.

Caller-search result: an initial facade-getter proximity screen produced nine
byte candidates. Three subsequent call-site screens produced 6, 20 and 63
candidates (overlapping sets), adding register forwarding to stack-argument
patterns. A broader unfiltered scan was refused at the existing 64-candidate
limit. Four private reports export 12,544 bytes and are indexed in
`profile-load-caller-index-20261106.json`; no arbitrary addresses or heap fields
were read. Thirty capture/metadata/unwind tests pass, including stream-boundary
handling of the new bounded patterns.

**Historical heuristic result, superseded by the exact-label trace below:** no
initiating caller was verified by those byte-pattern screens. Reviewed hits include
ordinary `+110` data fields, calls on other interfaces, argument setup consumed
by an earlier call, and a cross-function proximity match. The final 63-candidate
set is not exhaustively classified. None of these counts proves that the loader
is unused, startup-only or reusable at runtime. The scanner also does not cover
every instruction encoding or protected/dynamic dispatch.

Stop refining slot/argument byte heuristics as the primary discovery method.
The doubtful assumption is that slot number plus nearby argument preparation
identifies a profile-manager receiver. The next approach must establish the
manager's retained-owner/acquisition chain, then inspect a caller with receiver
identity established before interpreting its virtual dispatch. Do not launch the
isolated reload experiment from these unverified candidates.

### Exact controller trace — 2026-11-06

The native label `CPlayer::InitForzaProfile` corrects the class identity of
`a03430` / table `64c4b08`. `CForzaProfileManager::LoadProfileForPlayerFromDevice`
is `9632a0..96393a`, and dispatch `963886` invokes that player's virtual `+110`.
The function-pointer load precedes the call by64bytes, beyond the old heuristic.

Its verified direct caller `4e88700..4e88acb` carries native label
`SignIn::LoadPlayerFromDevice`; callers are `SignIn::SignInPlayer` (`4ea3920`)
and retained completion `4e6dc00`. It keeps player/user ownership and options,
then invokes the manager. This is a verified account-sign-in loading route;
no same-player storage-only switch or startup-only exclusivity follows.

Completion `976260 ->965300` checks callback status3 and profile state+3b8==2,
then calls `9679f0(controller,2)`. The latter queues category3,event3 with retained
player ownership. Direct load return2 also reaches it. These numbers belong to
separate return/callback domains and do not establish enum names.

Retirement `9572e0` is now connected to a proven player receiver: facade `+d8`
resolves `a016c0`, comparing each player's native-user pointer. `957339` calls
player virtual+128 (`9ff020`), then queues category3,event4 and performs native-user
service work. Its three direct callers are sign-in result/failure paths. This is
real profile-destruction evidence, but no save/drain/restore guarantee.

`PumpProfileStates` in main update calls `968500`, which retains the player list
and pumps each profile+2e0 using `9682d0`. Separate `968610` pumps SaveManager+438.
These are update/completion routes, not proof of a reusable profile transition.

The captured result jump table maps2->4e99658,3->4e9a14d,4->4e9a207,
5->4e999bc,6/8/10->return,7/9->4e99ed7,11->4e99a89,12->4e9a2f5.
The 7/9 branch formats error information then joins4e9a2f5; with a non-null
native user it reaches9572e0. **Correction:** the ready-profile branch in
InitForzaProfile returns2 at a03627/a03864, not7. Therefore the earlier claim
that an already-ready profile necessarily enters this destructive error route
was incorrect. It skips real loading and may publish another completion event;
that still does not establish profile replacement. No live call was made.
Result enum names remain unproved; numeric control flow is the evidence.

SignInPlayer's initiating route4e7f050 builds the local label SignInFinalize,
uses retained native user+5a0, and invokes4ea3920. Async continuation4ea9070
uses the same retained user and result handling. Its required foreground/account
state and the genuine means to enter/leave that flow remain under investigation.

The queued UI owner has table707a798 (installed by4e68bc0; destroyed4e69e90).
Slot4b8 ->4e942b0 checks pending59c, game-state predicateec7970 and retained
user5a0. Callback4ea8b70 (table707d110) retains selected native user5a0 and sets
59c. Installer4e715e0 passes weak-lifetime selection/cancellation callbacks to
native-user service virtual90. This is an account selection flow, not a server
storage selector.

Its only direct installer caller5239b00 skips the normal sign-in path when a
primary player already exists. An alternate config+31481 branch invokes all-
player destruction9570b0, native-user operations, user initialization955f70 and
notification96e0b0. 955f70 obtains/associates a player via facade+90 ->9fcdb0,
invokes CPlayer+110 with empty/default arguments, then applies display settings
through91a6e0 (Gamma/HDR fields). 96e0b0 publishes category3,event3 when+91 was set.
No server namespace choice, save/drain barrier or recoverable reentry is proved.

Later gate1 review links this alternate branch's virtuale8 to32b6230/32aaf60,
the same null-backed replacement-user factory used by Benchmark Mode. It does
not preserve the current native user. The flag's name remains unresolved; that
uncertainty no longer makes this branch a same-user reload candidate.

The config flag name is unresolved. A seven-hit displacement screen has only
one confirmed31481 access (the known action); six hits are instruction/314-field
collisions. A generic global-reference scan lacks RIP-relative MOV matching, so
its zero hits cannot establish absence of native-user-service ownership.

Further fixed captures confirm `a03627` writes2 and `a03864` returns it.
The asynchronous entry `91af80 ->96e220` starts state object8f15ba0 and immediately
pumps9682d0. Its12state handlers are currently undecodable at their registered
entries. Their behavior remains unknown; arbitrary byte disassembly is not a
load/retire/restore contract.

Native-user service ownership is now traced through singleton setter32ba1e0,
container constructor32a26d0 field+48 and service constructor32b3450. Its final
primary table is6c68ce0 (overwriting transient abstract6c684e0). Virtual90 ->
32ba740 creates a retained operation through32b6300/32b6050; op table6c68e18+10
resolves32b5770. It maps flags4/2 then calls wrapper5eac170, which queries GUID
01acd177-91f9-4763-a38e-ccbb55ce32e0 and dispatches interface+38. Local runtime DLL static evidence identifies this as `XUserAddAsync`: matching
GUID query returns secondary interface table315700, whose slot38 ->f7d40 uses the
literal API name. Runtime DLL disk SHA is
fca870d2f2f0634ba6ac1d8535130ae8a72db2ebf3f6e046fb0f9587bda47dcc.
The mapped canonical file and hash match; live SDK bytes were not compared.
Microsoft documents account selection/default-user behavior for
[XUserAddAsync](https://learn.microsoft.com/en-us/gaming/gdk/docs/reference/system/xuser/functions/xuseraddasync?view=gdk-2604).
This classifies the account selection operation, not the profile storage route. This establishes the owner/callback chain, not a callable
storage-switch API.

Private evidence index `profile-signin-state-index-20261106.json` records33new
reports/24,640CODE bytes including the corrected return proof. Focused32tooling
tests pass. No native load/cleanup, game-state write or new heap metadata read.

Next establish alternate-route semantics and storage/ownership arguments before
considering an isolated reload. Never toggle the unknown config flag.
Keep the same-player A->A then A->B->A acceptance criteria above. No live native
invocation, cleanup, provider change or game-state write has been performed.

### Serialized profile load recovered — 2026-11-06

The native data path is now connected:
`a37f80 ->a36db0 ->2b233f0 ->2b23040 ->2b20210 ->provider virtual30`.
`a37f80` sets SaveManager state+18=2, replaces retained owner+20 and buffer+28,
then binds callback64cacf0. Callback status3 at `a459f0` delivers a retained buffer
to `a3a270 ->a38210`; the latter invokes actual options/game-save readers929000
and927cc0 plus additional profile readers. Parse return2 becomes completion
status3 through97cc40; other returns become0. State+18 then resets and buffer+28
is released. These numbers occupy distinct return/callback domains.

`a36db0` selects provider via the profile's CPlayer/native user, copies profile
name+3d8, and constructs names according to numeric mode0/1/2/other. That does not
establish a server storage context. Candidate provider6bb5c90+30 ->2b92b20 exists;
current live provider type has not been observed. No account IDs or save values
were read to establish this call chain.

The load request has no visible busy-state rejection or reader drain in its
captured body. Its genuine upstream caller remains unidentified. The profile
unloaded event is queued *after* destruction in9572e0; it cannot be substituted
for a pre-destruction barrier. Therefore these findings do not authorize calling
cleanup/deserialization on the active gameplay profile. A safe retire/reenter
controller and Xbox restoration remain the feasibility gap.

Private `profile-storage-load-index-20261106.json` hashes the13new reports.

| Evidence | What it establishes | What it does not establish |
| --- | --- | --- |
| `src/profiles/save_proxy.c` | Startup-only provider selection, asynchronous snapshot transfer, and unchanged forwarding in Xbox mode | Swapping a loaded runtime profile or reinitializing native gameplay state |
| `src/profiles/native_folder.h` and `diagnostics/profile-initialize-caller.asm` | Build-checked startup initialize call returning at RVA `0x2b9129c`; an instance-specific provider-managed-root branch | A complete unload path or permission to redirect a running profile |
| `diagnostics/profile-adduser-caller.asm` and `diagnostics/profile-getfolder-caller.asm` | Startup add-user and folder callers around RVAs `0x2b7fdb3` and `0x2ba65c8` | Autosave quiescence, completion ownership, or fresh loading after removal |
| `src/trainer/profile_native.h` and `diagnostics/economy-native-metadata.json` | A supported-build credit accessor and names/types of some profile fields | Safe XP/garage mutation, economic transaction validation, or schema semantics |
| `tools/profile_server.py`, `tools/economy_store.py`, and existing tests | Snapshot isolation/revision conflicts and separate atomic ledger transactions | In-game authoritative economy or native profile restoration |

An SDK-style `UninitializeAsync` export implemented by the provider only closes
that provider's own state. Its existence does not prove that calling it can
unload the game's cached profile, garage, listeners, or active vehicle.
A changed folder name, a successful HTTP transfer, and an empty snapshot cannot
serve as proof that runtime profile ownership changed.

## Required native capabilities before implementation

Each capability needs the exact supported executable identity, caller ABI,
thread/context, object lifetime, asynchronous completion/cancellation contract,
and independent readback evidence. Addresses alone are insufficient.

| Capability | Required evidence |
| --- | --- |
| Save and quiesce | Native save completion; no pending writes, autosaves, economic actions, or callbacks can mutate the outgoing profile after the barrier |
| Unload and release | Native profile/garage/event detachment; all readers and callbacks release the outgoing generation before its storage or adapter can change |
| Select and load | Supported provider-context selection and native deserialize/initialize path for a fresh or persisted server profile, including garage, XP, credits, and active car |
| Restore and recover | The same complete loading path restores Xbox context after normal leave, join failure, timeout, or server save failure without cross-writing storage |
| Apply economy receipts | Verified native setters/actions for every supported economic field; game purchases/rewards routed through server transactions, with receipt reconciliation and duplicate suppression |

Do not implement a credits-only adapter and label the full economy authoritative.
Do not copy Xbox progress into a fresh server account. Do not use native memory
pointers, UDP player slots, display names, or a claimed host flag as persistence
identity or administrative authority.

## Proposed transition contract

The eventual coordinator must retain an operation ID and immutable binding to the
server identity, authenticated player, room, profile generation, and backend
revision. A server address alone is not a stable authenticated server identity.
The current LAN room key/capability storage does not establish a public-server
trust model; that belongs to admission/identity work in milestone 3.

| Phase | Required completion condition | Failure behavior |
| --- | --- | --- |
| Preflight while Xbox is active | Authenticate target server; verify adapter capabilities, safe native context, storage availability, and no unresolved previous operation | Refuse join before profile writes or remote-car creation; retain Xbox context |
| Save/quiesce/unload Xbox | Save completes; write barrier holds; native consumers/callbacks release the outgoing profile generation | Cancel admission. If ownership is uncertain, stop the transition and require verified recovery; never guess that Solo is safe |
| Load server profile and admit | Load the selected server/player revision through verified native APIs; read back all supported progress; publish ready only after completion | Discard only incomplete new staging state after leases drain, then restore Xbox through the verified recovery path; never repoint directories under active readers |
| Leave/save/unload server | Stop accepting gameplay/economic actions; drain session/native resources; persist pending work and reconcile uncertain commits; unload server generation | Preserve durable pending data and original server binding. Never upload server state into Xbox storage or replay uncertain awards under a new request ID |
| Restore Xbox and finish | Load/read back Xbox through native APIs; retire old callbacks; release transition leases; only then report Solo ready | Keep an explicit recovery-required state; preserve both storage contexts and logs. Never report success or free callback memory while ownership remains uncertain |

Joining server B while server A is active is a complete leave-A/restore-Xbox then
join-B sequence until a separately verified direct transition exists. Cancellation
and repeated connect/disconnect must converge on the same operation rather than
starting another unload or economic transaction. A process crash must preserve
pending server progress and never auto-import it into the next profile.

## Current admission boundary

`src/profiles/profile_session.h` inspects the startup provider's process-local
mapping. It preserves optional Xbox admission when the mapping genuinely does
not exist, refuses a required missing profile, and rejects an unreadable mapping,
invalid magic/readiness, or wrong room. The requirement flag accepts only absent,
empty, `0`, or `1`; malformed/oversized values fail closed.

This mapping proves neither public-server authentication nor ledger authority.
It is a compatibility check, not a runtime transition acknowledgement. Its ABI
is unchanged, and it does not authorize profile loading, server economic actions,
or startup-provider installation. Refusal messages explicitly state that runtime
switching is unimplemented; they do not instruct players to replace Xbox startup.

## Verification gates

- Exercise real admission code against missing, denied, unmappable, unready,
  wrong-room, and invalid state plus malformed/truncated flags. Verify handles
  and mapped views are released on rejection. `python3 -m unittest
  tests.test_profile_admission -v` runs this without a game or Wine.
- After native capability recovery, test save/unload/load in an isolated fixture
  with generation/lease ownership, delayed callbacks, cancellation, and failure
  injection at each boundary. A modeled coordinator alone is not native proof.
- In an isolated backend, test concurrent sessions, stale revisions, lost commit
  responses, restart recovery, and same-ID receipt retries before economic actions
  can reach native state. Existing ledger tests cover the backend, not this bridge.
- With user-operated live input, verify Xbox -> server -> Xbox on separate PCs,
  fresh/persisted server progress, switching between servers, disconnect while
  saving/loading, and server outage. Record actual garage/XP/credits and native
  cleanup separately from packet and fixture success.
- Keep shared NPC/destruction work behind independent native gates: stable prop
  identity, simulation ownership/handover, streaming, late joining, and unload.
  Existing tire marks/AI policy do not establish shared NPC or destruction replay.

## Next read-only investigation

Start from the saved initialization/add-user/folder call sites above. Trace the
native storage owner's shutdown/sign-out callers and their completion listeners;
record who owns the loaded profile, garage, autosave writer, and current-car
references. Then trace native reload after sign-in, including whether the same
owner can be initialized again after a completed unload. Compare a genuine
native sign-out/sign-in sequence before proposing any callable adapter.

Output should be a bounded capability report with executable hash, call graph,
ABI/thread requirements, completion/readiness observations, ownership references,
and unresolved assumptions. Do not call guessed methods, edit game state, change
installed provider mode, or infer runtime reload support from startup assembly.
No such read-only trace was performed as part of this documentation change.
