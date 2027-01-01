> Pause-menu car display verified (2026-11-07): the native PlayerBar now projects
> the physically sampled, server-authorized exact car through scoped getters for
> CarId, thumbnail URI, class and normalized PI. The user confirmed model1064 and
> a yellow F50; the yellow F50 picture stays correct after reconnecting. Native
> VM/current-car/save fields remain unchanged. A retained successful-delivery hint
> requests a fresh grant for the same copy on reconnect, rather than choosing a
> different same-model copy. Disconnect restored all four original getters and
> both native helpers finished cleanup. Scoped getter, nested mount, exact-copy
> resume and fresh-authorization regression checks pass. Evidence:
> `diagnostics/native-delivery-20261107/pause-car-bar-resume-live.json` and
> `pause-car-bar-final-postproof-checks.json`. This is an unpublished preview.

> Second-model live coverage (2026-11-07): catalogue model 2871 was purchased
> once for 25,000 CR with manufacturer paint index 1. The user confirmed correct
> physical color, matching automatically generated thumbnail, and smooth garage
> reopening. Balance is 23,456 CR with nine owned instances. No model-specific
> code change was needed. Custom paint/design selections remain unsupported.
> Evidence: `diagnostics/native-delivery-20261107/model2871-purchase-live.json`.

> Full-restart persistence verified (2026-11-07): the same preview retained
> eight cars, 23,456 CR, black/yellow F50 paint and both cached thumbnails. The
> user loaded both painted F50s in their saved colors after restarting FH6 and
> the preview. Evidence: `diagnostics/native-delivery-20261107/full-restart-persistence-live.json`.

# Native garage presentation — current preview status

The experimental preview now presents exact server-owned instances, including
models absent from the native owned garage, and delivers them through the native
player-car load path. It does not add ownership to the native save. The earlier
read-only ownership check retained all 58 native cars with no F50 added.

Candidate `1d26cce01b84acd3` established live proof for a newly purchased black Ferrari F50:
its native action popup delivers a black car, while My Cars shows one black F50,
one yellow and two red. The user reports smooth opening without a visible image
swap. The yellow car and its independent thumbnail were also verified earlier.
Candidate `7dd441b6aaba2ea5` fixes the roughly half-second blank-list interval
on repeat opening. The user reports "Blank delay gone; colors correct". Native
page-ready timing fell from 609,916 to 17,238 microseconds, with one full projection
and no repeated thumbnail query submissions. These measure the adapter owner
callback, not end-to-end screen latency. This remains an unpublished preview.

FH6's native renderer generates each manufacturer-paint thumbnail into memory.
The adapter caches the WebP under `%LOCALAPPDATA%\FH6MP\GarageThumbnails`, keyed
by supported executable/renderer version, model and manufacturer paint index.
A private uncached filesystem mount exposes cached images to native card loading.
Completed page-independent query sources are retained inside the authenticated
session; rows, label commands, callbacks and page references are rebuilt/released
for every page. The scoped filesystem mount still closes on every leave. Session
revocation and helper retirement clear detached sources too.
Only unpublished private row cells receive the URI; existing game assets remain
unchanged. Pending or failed rendering falls back to the stock card. Replacement
preserves exact instance selection and defers while an action popup is active.

Cold generation produced the verified yellow image without manual staging; a
fresh black purchase automatically produced a second image. After delivery,
source readiness, mount activity, mount references and retirement all returned to
zero with error zero. Reopened Get In Car delivered the black F50 again. Explicit disconnect then
reported both garage and purchase bridges absent with cleanup finished, proving
that detached source caches retired too; reconnect succeeded without errors.
Native rendering, cache validation, cache reuse, model-name
validation, generic catalogue fallback and cleanup have focused post-proof checks:
`python3 tests/run_garage_thumbnail_cache_native.py` and
`python3 tests/run_garage_catalog_native.py`. The post-proof cache checks cover
query-free reopening, fresh-page commands, invalid-source refusal and balanced
source/mount retirement.

Evidence: `diagnostics/native-delivery-20261107/automatic-thumbnail-cold-cache.json`,
`black-purchase-live-receipt.json`, `garage-reopen-cache-live.json`,
`catalog-cache-postproof-checks.json`, and `thumbnail-cache-postproof-checks.json`.
Live coverage is F50 manufacturer yellow/black; broader model/color coverage is
implemented but has not been individually demonstrated. Custom paint and liveries
are not represented by the manufacturer-index contract.

## Earlier results and investigation (superseded where noted above)

# Native garage presentation status

**Missing-model player-load proof (2026-11-07):** an isolated one-shot trial
replaced a pending native Giulia player-load description with stock Ferrari F50
model342. The user saw and drove the F50, confirming acceleration, steering,
braking and sound. The request retained player type0 and all non-model fields;
native request ownership and callback cleanup completed. A stable read afterward
found the original58 native garage rows and no F50 ownership. The user switched
back to Autodelta normally. Evidence:
`diagnostics/native-delivery-20261107/f50-player-delivery-live.json`.
This proves the player delivery primitive. Catalogue-backed absent cards and
server-instance integration remain unfinished; ordinary garage behavior is unchanged.

**Latest extra-copy result (2026-11-07):** unpublished candidate `e8ab95d56409148d`
shows four server instances, including two Giulias backed by independent native
rows and Select commands. Both load/select; same-model A→B selection commits
the exact server copy and requires a fresh ownership grant. Current-model action
popups receive a native Get In Car option without autoactivation. Disconnect
after page detachment finishes cleanup and restores original account bindings.
Native asset ID remains shared; physical Current Car badges are not yet
instance-specific. Absent-model delivery is still under investigation. See
`diagnostics/native-delivery-20261107/current-copy-menu-result.json`.

**Live result (2026-11-07):** candidate `07a77041ccc10c19` passes the native
server-owned list lifecycle. Actual My Cars shows one AMG Hammer3176. Selecting
it loads the car and server admission succeeds (preceding candidate; this
candidate changes only unavailable account XP boxing). Connected close/reopen,
reconnect, stale inventory withholding, within-session recovery, authentication
expiry, and explicit disconnect-open/close/reopen now pass in FH6. Final read-only
observation confirms all58 original rows and original descriptors after cleanup.

The expiry crash was captured: READ0x20 at3C85F20, RCX0, actual caller3C1CC0F.
A generic binding evaluator forwarded NULL to a custom value validator. The stale
account XP adapter was a concrete NULL producer; it now returns native numeric0.
Live expiry shows Server unavailable/level1/credits0 and an empty garage, then
recovers one Hammer/level3/98,456. No target fault was captured in the fixed trial.
Exact target-property identity is not fully mapped; caller evidence and the live
before/after trial support this fix without claiming every possible crash solved.

Cleanup revokes account/garage presentation before blocking joins. Attached pages
withhold once and retain recovery state; logical restoration waits for inactive
native flag AND complete registry absence. No active selector/index restoration.

Production build and focused portable/Windows filter, presentation, retirement,
account-header, and subscription-observer regressions pass. The account regression
covers expired, missing-policy, invalid-policy numeric values, normal mapping and
balanced references. Tests followed live proof. Evidence:
`diagnostics/garage-live-20261107-expiry-fixed/`, with earlier crash/caller capture
in `diagnostics/garage-live-20261107-retire-trial/`.

Ordinary garage loading remains disabled; explicit experimental preview uses
`python3 tools/open_account_preview.py --garage-ui`. Native purchases now pass the explicit --purchase-ui preview: server prices,
native confirmation, exactly-once debit and garage refresh (see server-economy.md).
Delivery of absent native templates and native ownership/count replacement remain
unfinished. This result completes filtering/selection/lifecycle, not the full
server garage integration.

## Historical investigation

**Crash quarantine (2026-11-06):** the user reports the game crashed after the
list disappeared; the game process has exited. No crash dump was found. The
last helper log records inventory withholding, auth expiry and pending cleanup,
not a successful restoration. The rebuilt helper unconditionally disables
garage DLL loading. The preceding display passes do not establish stability.

**Offline lifecycle replacement (2026-11-06):** expiry and subsequent valid
inventory refreshes now replace the projection directly from the retained
original collection. Preparation failures preserve the current projection;
notifications cannot reenter a transaction. The first collection/VM selection
and native group backup survive every refresh. Newly projected rows add retained
row/label backups; previously modified metadata is never recaptured.

Disconnect now empties an attached page and reports `CLEANUP_PENDING` (status 7).
Repeated pending work makes no further visual changes. Original logical state
is restored only after a complete, stable registry scan proves detachment.
Read failures and wrapper-depth exhaustion/cycles cannot prove detachment.
All active selector/index restoration calls were removed; this replaces the
stopped strategy rather than attempting a fourth selector fix. Cleanup never
notifies or calls closed controls, and original hover/index fidelity is no longer
part of the contract.

Sanitizer regressions cover 20 expiry/recovery/model-change cycles, preparation
and application failures, first-selection retention, reentry and balanced
references. The actual Windows fixture now executes the real worker `invoke`:
expiry, recovery, model changes, simulated close/reopen, disconnect while open,
repeated pending work, registry failure and detached cleanup all pass. Calls to
the removed selector/active-restore functions are fatal fixture errors. Six
portable account fixtures, the Windows account-header fixture, 15 garage Python
tests, 11 subscription-observer tests and production build pass. Production
quarantine is still verified in the binary. These are offline results, **not an
established crash cause or a live stability result**. No injection, deployment
or game input occurred. A process inventory found no running game.

Next live prerequisite: observe normal My Cars attachment/detachment read-only
in a restarted stock game, without loading the garage filter. Live disconnect
cleanup and reopening remain unverified. Purchases and missing-template delivery
remain unfinished.

The following observations describe earlier trials; pending live cleanup requests
were superseded by the crash quarantine above.

The historical native My Cars trial filtered its displayed rows using the authenticated
server inventory. The live preview showed one AMG Hammer and one Mercedes-Benz
tab, alongside Server Preview/level3/98,456 in the existing top-right header.
The first live disconnect restored58 original rows and their manufacturer tabs.
The latest preview also withheld every car when the authenticated inventory
expired. Synchronous restoration of the native selector index failed after three
variants. That game subsequently exited following a user-reported crash;
cleanup was never confirmed. Those trials do not authorize reloading a filter.

The live read-only check on 2026-11-06 found58 CarRecord rows, including exactly
one model3176 row. The preview server owns one instance of that model. The game
remained running and the original garage property descriptors matched before
and after. Screenshots showed the same car list and Server Preview/L3/98,456
header. This proves a presentation-model match; it does not insert or deliver a
server car or authorize any native save entry.

`src/accounts/garage_rows_native.c` runs one queued observation under both native
UI context and OS owner-thread checks. It obtains a retained collection through
the original getter, reads rows through the verified IList interface, reads
ModelId only on the exact CarRecord type, and releases all retained objects
before returning. Enumeration has a100ms budget and4096-row limit. The host has
a33second limit; stale queued work refuses reads. It exports aggregate counts.
It installs no hooks and changes no collections, selections or save fields.

The observer DLL stays resident after its worker exits. Its loader reuses only
the exact same binary and refuses unknown sibling versions. It is a dedicated
diagnostic and is not part of an ordinary client release.

Portable row-lifetime/bounds checks and the actual Windows ABI fixture pass.
The value-only `GaragePresentation` contract also passes its sanitizer fixture:
it accepts only a complete inventory matching the current account, session,
room, generation and ledger revision, and expires at the earliest account or
inventory deadline. A separate versioned host mapping publishes this contract to
`garage_filter_native.c`. An active account with stale or missing inventory gets
an empty presentation. The new offline lifecycle waits for page detachment before
restoring the original collection on leaving.

The native filter uses stock collection creation/insertion and the verified
group-rebuild routine. It caps matching native copies to the number of server
instances and keeps their server IDs separate from native pointers/garage IDs.
Its backup preserves collection, groups, VM selection,
group index and row label/group metadata. Detached-page cleanup touches logical
UI state without calling closed visual controls. Native code hashes and exact
property metadata are checked before activation; no garage getter hooks are used.

Verified native display collection methods:

| Operation | Supported RVA / receiver |
| --- | --- |
| Collection getter | `4D6E250(out, property, page)` |
| Count | `4EB450(collection + 28)` |
| Retained row | `4DAC00(collection + 28, out, index)` |
| Named integer | `30B3B70(row, "ModelId")` |

Page+4C8 is **separator placement**, not a source collection. Its supported
executable RTTI names `VWPSeparatorPlacement`; its pair callback compares group
keys. Groups use `ObservableCollection<IndexedEnumDataItem>`. Code references to
similar field offsets in other page classes are not safe garage update APIs.
Group rebuilding is now established at4D8EEB0; it constructs the same indexed
enum headers, updates row labels/group keys, and notifies the exact Groups and
CurrentGroupIndex properties. The similar4DB2BC0 collection setter notifies a
different property and is not used. The correct Collection field is swapped on
the native UI thread and its exact AB13800 descriptor is notified.

Rows currently require an available native garage template for that model.
Missing templates are counted and withheld. Native purchase interception and
delivery of a model absent from the native garage remain unfinished.

Run the focused portable checks:

```sh
make build/test_garage_filter build/test_garage_rows build/test_garage_presentation build/test_account_bar_locator
./build/test_garage_filter
./build/test_garage_rows
./build/test_garage_presentation
./build/test_account_bar_locator
```

The live observer requires the exact supported game and My Cars open:

```sh
make build/garage-rows.exe
python3 tools/run_garage_rows.py --pid <linux-game-pid>
```

Private evidence: `diagnostics/garage-rows-wu3wqgv2/` and
`diagnostics/garage-filter-live-20261106/`.
