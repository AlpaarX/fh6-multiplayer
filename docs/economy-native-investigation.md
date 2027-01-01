# Native economy evidence and remaining contracts

Updated 2026-11-04. Native server economy integration remains **unimplemented**.
The server ledger's atomic receipts are tested; they are not currently applied
to the game's credit display, XP progression, garage, purchases or rewards.
Normal Xbox startup remains unchanged.

## Proven scalar path

The trainer selects the loaded profile's `Main/Credits` field using exact profile,
map and value vtables and kind checks. Its callback revalidates the selected
profile, field context and cell before the existing getter/setter calls, then
checks readback and marks the profile dirty. This is standalone trainer behavior,
not multiplayer authority or a verified transaction interception path.

| Evidence | Proven observation | Limit |
| --- | --- | --- |
| `src/trainer/profile_native.h` | Loaded profile vtable `0x64a8d18`, map `0x64a8cf0`, value `0x6c96ca8`; resolves `Main` kind15 then `Credits` kind17 | Field identity does not establish all economy readers/writers or profile lifecycle readiness. |
| Saved getter RVA `0x5f3380`, 50 bytes | Calls helper `0x535b140`, reads a 32-bit cell, calls `0x535a9e4`, returns it | The captured body has no balance meaning, receipt validation or garage transaction. |
| Saved setter RVA `0xe23050`, 49 bytes | Calls `0x535b140`, writes the supplied 32-bit value, tail-jumps to `0x535a9e4` | Setting one cell does not atomically commit XP, inventory, rewards, save state or a server receipt. |
| `src/trainer/environment_native.h` | Native trainer callback validates identity, invokes scalar accessors and checks readback before acknowledgement | No durable receipt journal or game purchase/reward ownership is implemented there. |
| `src/trainer/money_hook.S` | Historical observer/one-shot setter runs inside the scalar accessor path | It is instrumentation that can record values; it was not run during this investigation. |

The two accessor bodies were checked against the supported disk executable
SHA-256 `b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5`.
Both exact saved bodies match their disk RVAs. The PE exception table independently
bounds the complete getter at `0x5f3380..0x5f33b2` (50 bytes) and setter at
`0xe23050..0xe23081` (49 bytes), both referencing unwind metadata `0x88a8ac8`.
Thus the saved bodies cover those complete scalar functions, rather than only
a prefix before an unseen transaction. Their saved-code SHA-256 values:

```
getter: 078a021bbf2d1fdb4237c75583e4608dd4a346ccef9a13ec9fecb21f755a4fb0
setter: 93c2d16b0acd99bf23e86e6f56f7e1ab0d1db0e19817ff3e45114f6b99a7101b
```

A bounded byte-pattern scan of the file's executable sections found zero direct
`E8`/`E9` references to those two accessors. This does not prove they are unused:
other callers can be transformed/protected, indirect, or inlined. In particular,
the existing profile investigation already demonstrates disk/runtime differences
at saved startup callers. An address pattern is only a candidate until instruction
boundaries and the containing function are verified.

## Validated live code evidence

The profile investigation's fixed named economy plan captured only the two
accessor bodies and scanned **104,443,107 executable code bytes** after supported
file/process/module validation. Both live accessor hashes match the saved/disk
hashes above. The scan returned **26 getter byte-pattern candidates and zero
direct setter candidates**. It did not read profile heap contents or balances.
Evidence was recorded in `/tmp/fh6-profile-economy-code-live-20261104.json` and
`/tmp/fh6-profile-economy-xrefs-live-20261104.json` by that validated reader; this
investigation analyzed those existing code-only outputs without another live read.

The follow-up named `economy_callers` plan captured 16 exact exception-table
fragments (17,298 bytes), followed by 751 bytes covering two chained parents.
Disassembly and exact relative-target checks now confirm **all 26 sites as actual
getter calls**, rather than leaving 24 byte patterns unclassified. Evidence:
`/tmp/fh6-profile-economy-callers-code-live-20261104.json`,
`/tmp/fh6-profile-economy-parent-code-live-20261104.json`, and the mechanical
coverage report `/tmp/fh6-economy-callers-classification-20261104.json`.

Unwind chaining establishes that fragment `0x15bf0a8` belongs to entry
`0x15bf030` through fragments `0x15bf066`/`0x15bf05b`. Fragment `0x3523a39`
belongs to generic type-dispatch entry `0x35238d0`. The remaining 14 captured
entries have no chained parent in their exception records.

### Classification of all getter sites

Receiver expressions below describe executable instructions; no receiver,
profile cell or current player value was read. A named role is given only where
supported by a code-referenced static literal or an explicit operation. Shared
field layouts are supporting relationships, not proof of a class inheritance.

| Getter call RVA(s) | Containing entry | Receiver / exact use | Classification and limit |
| --- | --- | --- | --- |
| `15bd4df` | `15bd3e0` | Object `+340`; result atomically copied to `+670` before virtual notifications | Season/revert state path; same function references `RevertVisualSeason when revertToItem is INVALID`. No credit/profile identity is selected. |
| `15bf16d` | `15bf030` | Object `+318`; copied under protected-cell helpers into object `+328` after state/virtual checks | Conditional protected-state copy, with the same `+340/+433` layout as the season family. It is not a receipt-aware purchase API. |
| `199a5cd` | `199a410` | Object `+b58`; scalar supplied to a virtual callback | B-layout component counter consumer; ownership is not a profile/credit lookup. |
| `199bf4e` | `199bda0` | Object `+b48`; scalar supplied to a virtual callback | Directly called by named challenge setup entry `19a61a0`; counter/control use, not garage insertion. |
| `199c5f2` | `199c3b0` | Object `+b68`; nonzero test precedes another callback | Directly called by named challenge setup; component counter condition. |
| `199f9f1` | `199f8f0` | Object `+b68`; emits value after a signed-delta update clamped at zero | A protected component counter adjustment/notification path. No XP field identity or award contract is established. |
| `19a124f`, `19a125d`, `19a12ca` | `19a10e0` | Reads `+b58`, `+b48`, computes their difference, and packages `+b68` | Component state/delta packaging with the same B-layout. Not a verified currency/XP transaction. |
| `19a2d99` | `19a2b70` | Object `+b68`; places scalar into a callback payload | Literal method pointer at static `.rdata` RVA `6930a08`, adjacent to named setup method pointer at `6930a10`; no native car ownership change is shown. |
| `19a6809`, `19a6817`, `19a687d` | `19a61a0` | Reads `+b58/+b48` difference and `+b68` while configuring callbacks/state | Exact static literal names `EntityModel::BucketListChallengeUpgradeComponent::SetupChallenge`. This entry directly calls `199c3b0` and `199bda0`; these are challenge setup/counter paths. |
| `298146f` | `2981040` | Object `+b8`; packages a step counter, dispatches a notification, then increments it using protected helpers | Numeric step/progression processing surrounded by floating-point interpolation and a 48-byte-element vector. Owning class remains unnamed; the accessor use is a step counter, not a selected Main/XP or credit operation. |
| `2c17a84` | `2c17820` | Record `+a0`; writes the scalar into output `+40` beside other common fields | Exact UTF-16 static literal `LiveStatsManager::FillCommonEventFields`. Telemetry/event-field collection, not economic mutation. |
| `3523a3e`, `3523a49` | `35238d0` | Two value cells from `[object+8]`; compares scalar results | Generic value-kind equality dispatch; kind comes from object `+10`, with other scalar/string comparison cases. No economic action or commit occurs in this branch. |
| `3527489` | `3527200` | Cell from `[object+8]`; passes scalar to writer with static field name `value` | Generic typed-property serialization, selected by value kind through a jump table. Not purchase/reward authorization. |
| `3528930` | `3528410` | Cell from `[object+8]`; formats scalar into a stream | Generic property display/debug formatting; same function uses `[Bin PropertyBag]` and `[Bin DatabasePropertyBag]`. |
| `5069eb9`, `5069f09`, `5069f29`, `5069fca`, `5069fea`, `506a251` | `5069db0` | Cells returned by virtual slots `+580/+588`; threshold comparisons and progress-update calls | Event-type switch with a confirmed `Main/Credits` property lookup via `9a2cb0`, comparing the result to the protected slot `+580` threshold. Another branch queries `Global/CareerChallenge/UniqueCompleted`. This is an economic availability/threshold lead; cost versus reward semantics and actual commit are still being traced. |
| `5310650` | `5310550` | Object `+4a8`; enum values 1/2 suppress a subsequent action | Edge-triggered state/event gate; its downstream `20f97b0` looks up `TransientCarTransactionSaveState`. The leaf `e22d50` fills three scalar fields, not a durable commit. Exact owning class and save completion remain under investigation. |

This rules out treating any of the 26 **getter operations themselves** as a
verified native purchase, garage insertion, XP award or receipt commit. It does
not assert that every downstream virtual call or unrelated native path is
non-economic. The last two rows' explicit callees are being traced separately;
unknown semantic ownership is not replaced by a guessed adapter.

### Static setter function-pointer references

The supported file's `.rdata` section (`RVA 639c000`, raw size `2b73600`) was
searched for both the exact absolute function pointer `0x140e23050` (8 bytes) and
RVA `0xe23050` (4 bytes). Both literal reference counts are **zero**. This rules
out those stored literal references in that specific section; runtime-populated,
encoded, indirect or inlined mutation paths are not excluded. No live vtable,
profile value, heap object or balance was sampled for this search.

### Concrete marketplace and transaction-state leads

The named `economy_ownership` plan added 1,287 code bytes and
`economy_transaction_helpers` added 1,118 bytes. This deeper trace recovered
semantic evidence that the initial getter-pattern scan alone could not show:

1. **Native credit query.** `9a2cb0` builds the characters `Main/Credits` on its
   stack, loads an owner field at `+48`, looks up that key through `922890`, and
   converts the property through `3523d00`. `5069db0` consumes the result as its
   credit amount when checking the requirement returned through virtual `+580`.
   The code was inspected; the query was never called and no amount was read.
2. **Marketplace requirement UI.** The insufficient-quantity path reaches
   `3a4ff20`, which uses the static localization namespace `InGameMarketplace`
   at RVA `6d0aff0`, chooses singular/plural forms and builds UI text. This is a
   confirmed economic availability/message flow, not a balance setter or award.
   A separate branch compares the `Global/CareerChallenge/UniqueCompleted`
   statistic to the same object's requirement; virtual `+588` remains a second
   scalar whose precise meaning is not established.
3. **Context ownership.** Queries `4e804b0` and `4e80500` obtain a shared service
   through `38b9cc0`, use virtual slots `+150` and `+130`, and release their
   temporary service references. This is a concrete owner-locator lead shared
   with the profile investigation; no returned object or vtable was sampled.
4. **Transient car transaction state.** `5310550` reaches `20f97b0`, which looks
   up the literal `TransientCarTransactionSaveState` at static RVA `6555c00`,
   performs reflection/type checks through `e14b10`, and calls leaf `e22d50`.
   The complete 12-byte leaf writes its three integer arguments to object offsets
   `+30`, `+34`, `+38` and returns. Those fields' meanings, owning profile
   generation and durable save acknowledgement remain unverified. This leaf must
   not be treated as a completed purchase or receipt commit.
5. **Confirmation callback boundary.** The marketplace path copies owner-bound
   callbacks into the confirmation helper `4ea2900`, which forwards them to
   `3a51170`. Exact live leaf code verifies `4cb9040` dispatching to receiver
   virtual `+5a0`, `5073ce0` to `+5a8`, and `5073db0`/`5073e90` to `+5b0`
   with different boolean arguments. Those leaves select the receiver from the
   callback object's `+8`; they do not themselves debit credits or mutate a
   garage. The concrete receiver type and virtual implementation must be bound
   before `+5a8` can be identified as a safe execution API. No callback was run.

Evidence files:
`/tmp/fh6-profile-economy-ownership-code-live-20261104.json` and
`/tmp/fh6-profile-economy-transactions-code-live-20261104.json`, and
`/tmp/fh6-marketplace-callbacks-code-live-20261104.json` (633 bytes).
The direct-code scan for `5069db0` found one caller, `5073c2e`; its containing
function is being examined rather than assuming a concrete offer type.

## Field metadata is not an adapter

The prior metadata-only capture records `Main/Credits` kind17, **`Main/XP` kind17**,
`Main/Level` kind3, `Main/TotalXP` kind4 and `Main/LastRewardedLevel` kind3. It contains
field names/types, not their values. Sharing kind17 does not establish that the
credit setter is a safe XP progression API. Level thresholds, cumulative XP,
reward bookkeeping, notifications, save ownership and concurrent readers may be
separate paths. No XP accessor or setter callsite has been verified here.

The saved `CGarage::RemoveCar` and `%sCareer_Garage` string-reference candidate
lists are empty and explicitly unverified. Neither a garage method name nor a
vehicle model ID establishes owned-car insertion/removal semantics, instance
identity, save format or a safe thread/ownership contract.

## Active architecture change — 2026-11-06

The user selected [server-owned account/UI integration](server-economy.md), with
server username and balance in the existing top-right pause header. Full native
profile replacement is deferred. First recover presentation bindings without
writing Main/Credits or an Xbox identity field. The backend needs authenticated
session-to-account mapping and server-approved display name/derived level.
Purchase/reward routing, server car-ownership enforcement and native vehicle
delivery remain independent integration requirements. A local displayed balance
cannot authorize spending. Existing scalar/transaction evidence above remains
valid; it does not prove a native UI adapter.

## Required native contracts

1. **UI and native ownership.** Establish the pause-header receiver, update thread
   and disposal/rebinding lifetime for a presentation-only server account. If
   native car/garage/profile objects are mutated later, verify their reader,
   current-car and callback ownership contracts first. Whole-profile replacement
   remains optional; its historical contract is not a prerequisite for UI-only work.
2. **XP and rewards.** Recover actual progression/reward callers and their thread,
   ABI, level/total bookkeeping, notifications and cancellation rules. A scalar
   XP write or a claimed event is not proof of a completed reward.
3. **Garage and purchases.** Establish native owned-instance creation, removal and
   purchase entry points, with stable instance mapping and failure cleanup. The
   server's instance ID must not be assumed to equal a native car/model identifier.
4. **Receipt commit and recovery.** Define how a verified server receipt is applied
   once under a matching profile generation, including crashes between native
   mutation, save completion and acknowledgement. Backend retry idempotency alone
   cannot prevent a native operation from being applied twice after interruption.
5. **Unavailable/unauthorized state.** Identify the real economic action gates so
   purchases/rewards cannot bypass the server while it is unavailable. Preserve
   native cleanup and avoid replacing authoritative economic state with arbitrary
   client snapshots or trainer-originated values.

Next evidence collection must be limited to validated executable code. Broad
profile heap discovery, the old money observer, current balance reads, save
capture, native writes/calls and automatic gameplay actions are outside this
investigation. No native economy adapter should be enabled until the missing
contracts and user-driven behavior are verified.

Next action — 1 minute: review the five native contracts before proposing an
adapter; ledger and scalar setter tests do not complete them.
