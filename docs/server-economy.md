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

# Automatic Autoshow catalogue — current result

All 498 models in the supported native Autoshow source are now present without
per-model setup. Default authenticated server account initialization imports the
bundled build-matching manifest atomically; `[economy] catalogue=manual` opts out.
102 focused post-proof regression checks pass, including fresh-server seeding,
atomic/idempotent import, administrator overrides and server ZIP contents.
New entries use native undiscounted BaseCost. Existing administrator prices,
disabled status and versions are preserved. No client-uploaded catalogue or price
is accepted. Static manifest and its validator ship in the standalone server ZIP.

Live proof: the user bought previously unprepared model1064 with manufacturer
paint7 for its native20,000CR base price. Exactly one debit and car grant changed
23,456→3,456CR, revision16→17, inventory9→10. FH6 automatically generated the
thumbnail; the user confirmed both the thumbnail and loaded color. Restarting the
preview/server retained498 entries and the unchanged balance/inventory. Evidence:
`diagnostics/native-delivery-20261107/full-autoshow-import-live.json` and
`full-autoshow-first-purchase-live.json`. Manufacturer colors remain the supported
paint route; choosing custom paint/designs still refuses confirmation.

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

# Native painted purchase — current preview result, 2026-11-07

Candidate `1d26cce01b84acd3` completes a real native manufacturer-black F50 purchase:
confirmation returns to Autoshow, exactly one server instance is created with
`paint_kind=1, paint_index=3`, and one 25,000 CR debit changes 48,456 to 23,456.
The revision changes 13 to 14 and the private inventory from seven to eight cars.
The four F50 cards show black, yellow, red and red; Get In Car on the black card
loads a black F50. FH6 generates the black thumbnail automatically.

Paint is stored per exact server instance, atomically with the car, debit and
receipt. The new buy wire message is 52 bytes and preserves the legacy 44-byte
route. The intent journal retains exact request bytes for replay; chosen paint is
validated again at native confirmation and receipt completion. The purchase route
uses native Back once the acknowledged receipt and refreshed inventory agree,
without invoking a stock native ownership/save grant.

The first black trial safely refused before confirmation and changed no ledger
state. Its cause was an ABI-width error: material `special` at +0x20 is a native
DWORD, while capture read a QWORD and included unrelated +0x24 bytes. The fixed
reader retains the existing model, resource, manufacturer-index, material and
consent consistency checks.

The private trial account received 25,000 test credits before this purchase; no
native wallet or ownership save was edited. Evidence and before/after state:
`diagnostics/native-delivery-20261107/automatic-thumbnail-purchase-baseline.json`,
`black-purchase-blocked-page.json`, and `black-purchase-live-receipt.json`.
This remains an explicitly enabled unpublished preview. Historical limitations
below about missing-model delivery or paint persistence are superseded by this
result. Physical Current Car badges still use shared native model identity.

## Earlier purchase results and investigation

# Native purchase flow verified — 2026-11-07

Native purchases are verified in the experimental preview (2026-11-07).
The existing Autoshow/paint Buy flow shows the authoritative server price and
uses a native confirmation popup. Confirming commits an idempotent server intent;
it never calls the stock local purchase/save path. The header and garage refresh
from coherent authoritative state. Giulia4147 and Autodelta3494 each cost25000:
credits98456 ->73456 ->48456, revision2 ->3 ->4, inventory1 ->2 ->3. The Giulia
appeared in My Cars and Get In Car loaded it with server authorization. Final
candidate also shows all3 server-owned cars after reconnect.

Cancel and confirm-after-disconnect do not change the ledger. Leave restores
original price bindings, native wallet99069049 and all58 native rows. The native
consumer retains guards for an outstanding popup until the color page detaches;
read-only purchase status then confirms bridgeabsent/cleanupfinished. Caller-owned
input functors use private shadow tables; immutable game vtables are untouched.
An earlier immutable-table candidate exitedcode0 before confirmation, with no new
crashreport; its exact cause remains unknown.

Capability16 adds authenticated per-model quotes and buys without client prices.
Quote replies bind persistent server namespace, current account revision, model
and catalogue version. The Windows journal writes/flushed exact intent BEFORE
send and survives transport-room/session changes. Unknown outcomes retry the same
request; completion waits for current account/inventory containing the granted
instance. Tests were added after live proof:47 focused Python auth/server/protocol
tests and the actual Windows wire/journal fixture pass. Production build passes
with the same4 existing unused-function warnings.

Run `python3 tools/open_account_preview.py --garage-ui --purchase-ui` for the
explicit unpublished trial; ordinary native purchase loading remains disabled.
Extra-copy delivery and exact-instance selection now pass the experimental
preview. A second Giulia purchase changed48456→23456, revision4→5, inventory3→4.
Separate native rows and Select commands represent both instances. Native Get In
Car is added to the current-model action popup when missing; opening it does not
activate a car. Explicit A→B selection produces distinct instance commitments and
fresh server authorizations. It reuses the existing local native asset ID; both
physical Current Car badges still reflect that shared asset. Detached disconnect
restores original account bindings and finishes adapter cleanup. Post-proof
wire/server, sanitizer and Windows native fixtures pass. Evidence:
`diagnostics/native-delivery-20261107/current-copy-menu-result.json`.

Missing-model delivery remains unfinished: a model without a native template is
still withheld. No Xbox garage ownership is created and chosen native paint is
not persisted.
Unsupported catalogue/payment routes refuse rather than invoke local grants.

Evidence: `diagnostics/native-purchase-20261107/live-result.json`, native popup,
price/header/garage screenshots, exact caller/getter captures and helper logs.
No commit, release or publication performed.

## Previous admission and account experiments

# Owned-car admission and purchase transition verified — 2026-11-06

The local preview enforces actual server-owned instances before relaying cars.
Its empty garage rejected model3176 with403. One authenticated25,000 purchase
created exactly one instance, changed native credits123,456 ->98,456, and the
running client became **Car authorized**. Retry did not debit twice; forgedprice
was400. Header stays Server Preview/level3. Revocation and database failure fail
closed in tests. See [owned-car admission](owned-car-admission.md) for protocol,
configuration and limits. Native autoshow/garagefilter/differentmodeldelivery
remain unfinished; the positive check used an already-loaded native car.
Current local previewf66ba1a9ea7b is connected; published release is unchanged.

# Local interactive preview — 2026-11-06

Run `python3 tools/open_account_preview.py` to open the unpublished GUI/helper
pair with a private authenticated loopback server. The title says **Account
preview**, footer **Preview** and its build ID. Choose **Connect**, then inspect
the Solo pause header for **Server Preview / level3 /123,456**. This session lasts
until Disconnect; it is not a30-second trial. The seed account/settings/logs are
separate in `launcher-state-account-preview/`. The ordinary launcher shortcut and
signed published feed are unchanged. Closing the preview cooperatively cleans up
its helper and stops its private server. Native garage/ownership work is pending.

# Native name, money and level visually verified — 2026-11-06

The native pause header displays Server Trial / level3 /123,456 and then98,456
following a server-validated25,000 purchase. Leaving restores the original header
and level6. Two stock-level trials each received60 authenticated snapshots,
restored all four getter descriptors and left the game alive; converter slots
remain unchanged. Private screenshots/logs: diagnostics/account-trial-d1cqooze.
The server owns canonical XP2200 with1000 XP/level. A read-only public curve maps
server level/fraction into native presentation input33000; no real profile XP,
saves, native curve or converter vtable is changed. Display levels1..2999 supported.
The earlier crashing converter/custom-box-table attempt is quarantined, cause
unresolved. The working route uses the existing native numeric box factory.
Native purchase/garage routing and owned-instance admission/use remain unfinished.
Diagnostic gate stays off by default; no release published. Older notes below
are historical and superseded by this result.

# Native name/money and committed debit verified — 2026-11-06

The existing pause header now visually shows the authenticated server account:
Server Trial /123,456. Aftera server-priced25,000 purchase overprovisionedHTTP,
it updates to98,456 fromtheUDPaccountprojection. A duplicateintent returns the
same receipt anddoesnot debit twice; forgedprice is400. Oneownedinstanceexists
in theledger. LeavingrestoresnormalXboxheader; all3getterpointers arerestored;
game staysalive. Private screenshotsandstructuredlogsareintrial directories
r_d0dt8o anddhjdc1jy. This doesnotprove nativegarage/purchaseUIintegration.

A typed existingownerlookup resolvedthebootstrapcycle: registeredgetterhooks had
noinitialreceiver to notify. Followthe two exacteventIDs registeredbythebar,
validatewrappervtablechain and ownerbacklink, thenretainbar/profileonbothverified
UIexecutioncontextandOSownerthread. Native propertynotificationsnowre-readthe
scopedgetters andnativeAVUIstring/uintfactories renderthe servervalues. No native
save/profilevalues arewritten, andthe packagedUIarchive remainsunchanged.

The native levelstillshowsXbox6 whiletestserverlevelis3. XPproperty/type andnative
convertersare thenextissue; nativegarageandownedinstanceadmission/use remain
unfinished. Adapter staysbehinddiagnosticgate untilfullacceptance. Earlierfailed
trialnotesbelowarehistorical; thefinaltypedownerbootstraptrials above supersede
that UIbindinguncertainty.

# Live header trial outcome — 2026-11-06

The authenticated transport and UI work execute, but the native header has NOT
changed. Three bounded post-guard trials received60snapshots each, with scoped
credits/name getter counts0; userconfirmed unchanged header afterpauseclose/open.
All3metadata getters restored aftereach trial and game stayedalive. Status2 means
UIworkran, not headeracceptance. The diagnostic nowrequiresfreshscopedgetter reads
toPASS. Counters are filtered; zero countsdo not prove zero rawhookcalls.

Live retries stopped per the user's three-failure rule. The doubtful assumption is
that substituting registered gettermetadata reaches active/cachedheaderbindings.
Next establish the concrete existingdata source and bindingdispatch usingits
registered subscriptionowner; inspect CODE/structuralmetadata, notcurrency/save
values. No further nativecall/display retry until thatmissingcontract isproven.
The adapter remains gated/offbydefault; fullserver-accountgoal isunfinished.

# Implemented account boundary and native trial — 2026-11-06

Provisioned gameplay identity now maps to a stable server account using a
purpose-separated SHA256 identifier. Display names come from the server allowlist.
`GET /v1/account` returns server credits/XP/cars plus name and derived level;
provisioned HTTP mode refuses opaque profile snapshots and arbitrary bearers.
Purpose-bound HTTP capabilities never send the gameplay PSK as a bearer.
The authenticated UDP connection carries read-only binary account snapshots tied
to the envelope session and request nonce. Client polling rejects wrong identity,
stale session/revision and changed money/XP at an equal revision.

`account-server-id` in the state directory is the persistent ledger namespace;
it must be backed up with profiles.sqlite3. Random transport room keys are NOT
ledger namespaces. Concurrent initializers atomically publish one private ID.
The explicit default level policy is1+XP//1000; `[economy] xp_per_level` configures
it. This policy has not yet been connected to the native XP level converters.

The native presentation adapter and host mapping are implemented behind
`FH6MP_ACCOUNT_UI=1`. Portable ASAN/UBSAN and actual Windows ABI/ownership fixtures
pass, and the helper builds. Live header acceptance is pending. The first live
trial failed safely before installing hooks because the guard expected RW and the
actual metadata pages use copy-on-write. The guard now accepts exactly RW or COW
with every metadata/build check retained. Do not publish/enable by default until
actual header rendering and leave/reconnect acceptance pass. Native purchases,
rewards and garage selection are not routed or blocked yet; car-instance server
admission/use validation is still missing. Backend authority alone does not meet
the full gameplay acceptance criteria below.

# Server economy

## Selected direction: server account in the native pause header — 2026-11-06

The user selected server-owned progress with server validation. Whole-profile
replacement and Xbox account switching are no longer required mechanisms. In a
server session, the existing top-right pause-menu username and money display
must present the server account's name and authoritative credits. Level and
owned cars also belong to that server account. Xbox sign-in may continue to
provide game access; it is not the server account's identity or balance source.

This is the active implementation direction. The A -> A hot-reload feasibility
experiment is deferred and is not a prerequisite for a read-only header adapter.
Native UI binding, garage integration and economic action interception remain
UNIMPLEMENTED; changing this design does not establish those capabilities.

1. **Authenticated account projection.** Bind the authenticated gameplay session
   to one room/player economy account. Existing relay PSK identities and economy
   installation capabilities are different identity systems; require an explicit
   authenticated mapping, never assume equal IDs or trust a displayed name.
   Extend the server account response with a server-approved display name and a
   level computed from server XP policy. Neither field exists in the current
   GET /v1/economy response yet. Current fields are revision, credits, XP, owned
   instances and pending rewards.
2. **Native header presentation.** Identify the actual pause-header view model
   and bind its name/credits presentation to the current server account revision.
   Preserve the native layout. Do not write Main/Credits, account gamertag or
   persistent Xbox profile fields merely to update this display. The standalone
   trainer setter and a floating overlay are not a completed native header
   adapter. Local UI tampering must have no effect on server purchasing power.
3. **Server transactions and owned cars.** Send purchase intent; the server
   checks identity, catalogue version, price, funds and revision, and returns an
   idempotent receipt plus authoritative state. Acknowledge the new balance in
   the header only from that state. Native purchases/rewards must be routed or
   disabled in server mode so they cannot grant server assets. Validate selected
   car-instance ownership on the server before gameplay admission/use. A native
   car model, local garage entry or client save is not ownership proof. Safe
   native delivery/selection and current-car cleanup are separate missing work.
4. **Session lifetime.** Accept account updates only for the active authenticated
   server session and increasing account revision; reject stale-session replies.
   On loss of account service, show unavailable/stale server state and disable
   economic actions rather than presenting Xbox funds as usable server money.
   On leave, remove the presentation adapter and restore normal native bindings.
   Dispose native UI references on their verified owning thread/lifetime.
5. **Acceptance.** Observe the existing pause header showing a test server name
   and balance; perform one server-approved purchase and see the committed debit
   once; reject forged balance, double-spend and unowned-car requests; reconnect
   to the same state; leave and observe normal Xbox presentation with its save
   untouched. Backend tests and a visual mockup alone do not pass these checks.

First bounded milestone: a read-only native pause-header adapter fed by the
authenticated account projection. Stop general profile-lifecycle scans. Recover
the two display bindings before enabling purchases or native profile writes.
Static supported-build labels PlayerCredits (64c7270), GamerTag (68c79d8),
FormattedGamertag (6e551b8) and WatermarkGamertag (70bc408) are discovery leads
only; none is yet verified as the top-right pause-header binding. PlayerName
labels can also refer to spoken character names, so they are not identity proof.

### First native UI trace — 2026-11-06

Three bounded read-only reports export3,514 CODE bytes, privately hashed in
server-account-header-index-20261106.json. Exact label references led to native
property registrations and type-checked callbacks. Type identity avoids two
false header leads: PlayerCredits callback4d70530 reads UI receiver+4b0 but its
receiver's type getter4d688b0 ->4d4b770 constructs **CarColorSelect**. GamerTag
callback4f805e0 belongs to **MessageListData** through4f7de20 ->4f6c390. Neither
is proof of the requested top-right header.

FormattedGamertag is more relevant: registered callback4306830 returns retained
receiver+80; setter4314520 forwards to43220b0. Its type getter4303e80 ->42f9df0
constructs **UserProfileDataSource** from the exact static name at6e21478.
The current display path is not an Xbox account mutation API. Next establish
whether this data source feeds the actual pause header, how it refreshes, and
which source supplies that header's money. Do not call the setter or mutate+80
until the concrete receiver, owner thread and lifetime are verified.

No native UI change, save write, hooks, native calls or new heap-field reads
occurred. The UI remains unchanged.33 focused capture/metadata/unwind checks
pass; those checks validate research tools, not UI integration or server authority.

### Pause-header binding identity established — 2026-11-06

The packaged `media/UI.zip` supplies readable XAML. XML checks establish this
exact resource chain, rather than inferring the header from similar names:

| Asset location | Binding established |
| --- | --- |
| Scenes/Anthem/A_PauseMenu.xaml:387 | TopBar is PlayerBarControl, style A_Style_PlayerBarControl, explicit template A_ControlTemplate_BigPlayerBar. |
| Resources/Anthem/Shared_Bars.xaml:707 | That style sets DataContext to PART_UIPlayerData. |
| Resources/Anthem/Global_DataSources.xaml:9 | PART_UIPlayerData is instantiated as PlayerBarDataSource. |
| Resources/Anthem/Shared_Bars.xaml:545 /561 | BigPlayerBar's username is UserProfile.FormattedGamertag; money is Credits through the numeric display converter. IsCreditsIntroduced controls credit visibility. |
| Resources/Anthem/Shared_Bars.xaml:539 | Level control uses UserProfile and A_ControlTemplate_PlayerLevel_WithPrestige. Shared_PlayerLevel.xaml reads XP through native level/prestige converters, not a standalone Level field. |

Native CODE connects these property names to the same concrete type:
39b4d40 registers Credits getter39a3eb0 and setter39b0200;
39b63b0 registers UserProfile getter39a4bc0 and setter39b0d30.
Both use type getter39a34c0 ->399b8c0, which builds the exact name
PlayerBarDataSource from static6d3bb88. Credits getter reads receiver DWORD+80;
its setter changes that UI field and sends a property notification through
3b9d7b0. UserProfile getter returns retained receiver+78, with its registered
value type4303e80 (UserProfileDataSource); setter forwards39b70e0. This connects
to the previously recovered formatted-name property. These offsets belong to
different UI types: PlayerBarDataSource+80 is the credit DWORD, while
UserProfileDataSource+80 is a retained formatted-name object. Do not conflate them.

This establishes packaged layout and native reflection identity, not the actual
live TopBar receiver or safe invocation. No callback was called and no UI fields
were read or written. Source layout may be cached/shared; editing UI.zip or a
global UserProfile object is not an implemented session-scoped adapter. Prefer
a scoped presentation projection for the target header, preserving native
bindings and other shared consumers. Its native registration, owner thread,
update/disposal and leave/reconnect behavior remain to be recovered. Server level
must also match the server's XP policy; native XP converters are not authority.

Private server-account-pause-layout-20261106.json hashes the archive and four
members and records the XML checks. server-account-pause-binding-index-20261106.json
hashes3 further reports /8,144 CODE bytes, separate from the earlier UI index.
First binding-discovery milestone is complete. Next inspect the typed UI
update/notification and lifetime path; no more profile-load/slot-proximity scans
are needed for that milestone. The native header adapter is still unimplemented.

### Native UI update and cleanup trace — 2026-11-06

**Result:** a typed deferred-UI callback route and ownership cleanup are now
recovered. The presentation adapter has not been implemented or invoked.

| Path | Verified CODE behavior | Integration consequence |
| --- | --- | --- |
| Property notification3b9d7b0 ->3c65ef0 | Uses source+20, selects listeners by property identity, copies/retains them, invokes listener virtual38/50 and releases the copies before returning. | Delivery here is synchronous on the calling thread. Setter discovery does not authorize network-worker calls. |
| Deferred work38d2730 ->301cbf0 | Copies a callable. Inline branch is labelled by exact UTF16 RunDeferredUIWork::Inline at6c27b20; requires dl=true, dispatcher context+b0 present and equality with current TLS execution-context slot1. | This is an execution-context check, not a recovered OS thread ID. Constructor uses dl=false and therefore queues. |
| Queue and invocation | 301cbf0 clones the callable into wrapper6c27db8, binds3013340, and submits through3ad4980 with numeric100. 3ad4980 retains the work and appends it to dispatcher+40;3013340 invokes callable virtual10. | A real retained work path exists. Queue pump/thread observation, cancellation and completion acknowledgement remain unverified; submission alone is not completion. |
| Source/callback lifetime | Constructor399f0e0 installs table6d3b310, retains its source in callback6d41838 and schedules39a4ee0. Callable cleanup194cbd0 drops that retained source. Source destructor399fa60 releases subscriptions/retained owners, UserProfile+78 and notification owner+20; scalar delete39a0490 optionally frees0x108 bytes. | Retention protects object memory, not logical server-session validity. No destructor should be called manually to leave a server. |
| Native refresh39b2760 | Assigns/references UserProfile+78 and notifies UserProfile. Calls920640 with its profile argument, compares to UI credit DWORD+80, writes changed value at39b29b3, then notifies Credits through the registered property. | Normal game refresh will overwrite a one-time UI name/balance assignment. Do not fight it by repeatedly overwriting Xbox profile fields or modifying a shared UserProfile object. |

The scoped adapter must meet these five conditions before a server presentation
trial: the current live TopBar/data-source recipient is identified; updates run
in the verified UI context; each queued payload owns its copied server values;
the UI-side apply checks active authenticated session generation and monotonic
account revision; and leave removes the server presentation while preserving
native bindings and releasing owned references on their correct context. Logical
disconnect must invalidate pending payloads even while callback references keep
the UI source alive. No native cancellation guarantee has been recovered.

Next bounded action: recover a read-only lookup of the actual active header/UI
source and its lifetime identity. The queue/global code links above do not yet
identify the current recipient. Keep any observation bounded to structural UI
metadata; do not read balances, usernames or save contents merely to locate it.

Private server-account-ui-dispatch-index-20261106.json hashes9 reports /10,258
CODE bytes, separate from earlier indexes. The initial capture's window name
bar_initial_callback_delete_39b30d0 was incorrect: that function clones a retained
callable;194cbd0 is its destructor. Source plan label now says copy. No new UI
heap fields, game writes, native calls, hooks, archive edits or installation were
performed.33 focused capture/metadata/unwind checks pass; these are tool checks,
not proof of a working UI adapter.

## Existing backend status

Status: server ledger and HTTP transaction API implemented and tested. **Not yet
connected to the game's credit display, XP, rewards, purchases or garage.** The
existing native save provider is incompatible with strict economy mode. Do not
activate strict mode for a game session until its native economy adapter exists.
The current running game and profile service have not been switched.

The server owns credits, XP and individual car instances in SQLite, keyed by room
and private installation identity. New accounts start with zero credits, zero XP,
and no cars. Native snapshots and Xbox saves never initialize or update these
records. Loading a snapshot containing a billion credits cannot change the ledger.

## Authority

Players may read their account and catalogue, claim a host-issued reward, or buy
a listed car. Every reward is bound to one room and player and can be claimed
once. The host issues credits, XP and cars through a local command on the server;
there is no network administration or minting endpoint. A room key, a name, peer
1, or an `is_host` flag never grants economy administration. The host's game
client follows the same player transaction rules; host administration requires
access to the server machine and its database.

Prices and car availability come from the server catalogue. A purchase supplies
the car model and catalogue version, never a price. Purchases atomically debit
credits, create a distinct car instance and append a receipt. Multiple cars of
the same model are supported. No selling, transfers, upgrades, automatic race
awards or client-supplied balance/XP/garage replacement are accepted yet.

Transactions require the current economy revision and a unique 32-hex `request`.
Retry an uncertain request using exactly the same identifier and body: it returns
the saved receipt without granting or charging twice. Reusing an identifier with
different contents, stale revisions, exhausted rewards and overspending are
refused. Database failures roll back account, car, reward and receipt together.

## Local host commands

Run from `multiplayer/`. `PLAYER_ID` means the 64-hex hash of the installation's
player capability, not the capability itself or an Xbox account ID. Keep the
capability private. `players` lists ledger identities that have contacted the API.

```sh
python3 tools/economy_admin.py players
python3 tools/economy_admin.py show PLAYER_ID
python3 tools/economy_admin.py catalog 1215 25000
python3 tools/economy_admin.py reward PLAYER_ID --credits 50000 --xp 1000 --reward-id 0123456789abcdef0123456789abcdef
```

Only add car model IDs verified for the supported game to the catalogue; this
backend checks numeric bounds, not game asset existence. Reuse `--reward-id` when
retrying an administrative award so the reward cannot be issued twice. The
optional `--model ID` adds a car to a reward. A pending reward enters the account
only when claimed. `catalog MODEL PRICE --disable` removes it from sale while
preserving previously owned cars. No credential or Xbox save is packaged.

The player client reads the existing private `fh6-server-profile.ini`; no token
needs to appear in shell history. Against a server running the new API:

```sh
python3 tools/economy_client.py --config PATH_TO_PRIVATE_INI balance
python3 tools/economy_client.py --config PATH_TO_PRIVATE_INI catalog
python3 tools/economy_client.py --config PATH_TO_PRIVATE_INI claim REWARD_ID
python3 tools/economy_client.py --config PATH_TO_PRIVATE_INI buy 1215 CATALOG_VERSION
```

This changes the server ledger only, not the current in-game garage or balance.
The client saves an in-flight transaction ID/body before sending. After a timeout
or uncertain server error, use `retry` with the same configuration to recover its
receipt without duplicating the transaction. A pending request prevents another
purchase/claim until resolved. Pending files contain an identity hash and request
details, never the private capability. Do not delete a pending request to retry.

## HTTP contract

All routes require `X-Room-Key` and `Authorization: Bearer PLAYER_CAPABILITY`,
as the existing private profile service does. The server derives player identity
from authentication. Player IDs supplied in request bodies are refused.

| Route | Input / result |
| --- | --- |
| `GET /v1/economy` | Revision, credits, XP, car instances, pending reward IDs |
| `GET /v1/economy/catalog` | Available model IDs, prices and catalogue versions |
| `POST /v1/economy/claim` | Exactly `request`, `revision`, `reward` |
| `POST /v1/economy/buy` | Exactly `request`, `revision`, `model`, `catalog_version` |

Successful requests return HTTP 200 and JSON. Invalid or extra fields return
400; unauthenticated requests, unauthorized rewards, unknown admin operations and
direct state replacement return 403; revision/price conflicts, insufficient funds
and previously claimed rewards return 409. Storage failures return 503; retry the
same request identifier. Duplicate JSON keys, noninteger values and oversized
requests are rejected. There is no endpoint that accepts an event's claimed cash
or XP as proof of completion. Automated gameplay rewards need server-validated
events before they can safely issue rewards.

To run an isolated backend in strict mode on an unused port:

```sh
python3 tools/profile_server.py --db /tmp/fh6-economy.sqlite3 --port 20069 --authoritative-economy
```

Strict mode rejects old snapshot downloads with 409 and uploads with 403, so the
old provider cannot bypass the economy. Without this flag, the service retains
legacy snapshot compatibility alongside the separate ledger. **That legacy game
path remains client-controlled and is not protected by the ledger.** Do not claim
that adding these tables makes the current game session economy authoritative.

## Remaining game integration

The selected direction above separates server-account presentation and authority
from native save-profile replacement. The historical
[runtime profile transition contract](session-profile-transition.md) applies if
that optional mechanism is revisited. No native UI/economy adapter is enabled
by these backend tools.

The verified native credit getter/setter is insufficient to integrate XP,
inventory and ordinary purchases safely. The adapter must read server receipts,
apply approved state through verified game APIs, route economic actions through
transactions, and refuse economic actions while the server is unavailable. It
must also keep arbitrary client snapshots from replacing economic state. Native
garage/XP APIs and gameplay event validation still require investigation and live
verification. The standalone trainer remains separate software; no trainer
protocol or special trainer support was added to multiplayer.

Verification: `PYTHONPATH=tools python3 -m unittest discover -s tests -p test_economy.py -v`.
Tests cover real HTTP, forged administration, snapshot bypass, player/room
separation, receipt retries, concurrent double-spending, catalogue changes,
one-time rewards, caps, storage rollback and persistence.


## Service organization and schema versions

The canonical backend is now in `server/services/`; existing
`tools/profile_server.py` and `tools/economy_store.py` remain compatibility entry
points. The optional HTTP service is still separate from the gameplay relay and
is not automatically started by it. Workspace default database/config paths and
existing room/player identities are unchanged.

Component migration version 1 atomically creates/adopts the known prior schema
and records `fh6_schema_versions`, preserving existing snapshots, ledger balances,
car instances, rewards, and receipts. Unsupported future versions, malformed
metadata, changed schemas, and missing versioned tables are refused. Stop the
service and take a consistent SQLite backup before an update; restore into a new
path if recovery is needed. No active database was migrated in this implementation
pass. See [the investigation and migration evidence](profile-api-investigation.md).

Native runtime profile switching, economic API integration, and stable identity
mapping from authenticated gameplay to persistent progress remain unfinished.
Normal startup stays Xbox; these backend changes do not enable server startup
mode or modify a loaded game profile.

Native transaction evidence and remaining ownership/commit requirements are
tracked in [the economy investigation](economy-native-investigation.md). Existing
trainer scalar accessors do not implement this server adapter.
