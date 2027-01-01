# Latest update — 2026-11-07

Automatic Autoshow catalogue is complete: default authenticated servers seed all
498 supported-build Autoshow models with native base prices, preserving admin
prices/disabled entries. An unprepared model purchase, exact debit, manufacturer
paint, thumbnail, delivery and preview/server restart passed live. 102 focused
regression checks pass. Manufacturer paint is supported; custom paint/designs
remain unfinished. See PICKUP.md and docs/server-economy.md for current state.
The older pause and native-progress notes below are historical.

# Multiplayer tasks

**Live testing paused at user request on 2026-11-05.** Local integration checks
and unsigned preview.7 packaging are complete. New product work below is scoped
to research and planning with the user. Native research frontiers:
[PICKUP.md](PICKUP.md).

Updated 2026-11-05. This is the current backlog. Implementation evidence and
historical results are in [PICKUP.md](PICKUP.md) and the
[earlier task snapshot](docs/task-history-20261104.md). Checked code tasks do not
certify unchecked native/gameplay/platform acceptance.

## Goal and current candidate

Deliver a launcher and the same standalone configurable server on an owner's PC
or dedicated machine, independently of the game, launcher or connected host.
The initial release may retain **two players**. FiveM/SA-MP describes deployment
and administration direction, without claiming feature/API parity.

Reviewed candidate is **0.1.0-preview.7**, unsigned/unpublished; its pinned
container passed **287 tests, 4 optional skips** plus native builds/fixtures and
research/trainer builds. Capability/recovery/native-investigation tooling changes
are included in the checked source; native gameplay acceptance remains pending.

| Evidence | Path / boundary |
| --- | --- |
| Client/server | `build/client-releases/fh6-client-0.1.0-preview.7.zip`, `build/server-releases/fh6-server-0.1.0-preview.7.zip` |
| Offline receipts | `build/resume-review-20261105/` |
| Live evidence | Full schema-2 acceptance remains **PENDING**. Single-PC authenticated connection, AI suppression, pause/resume, owned-car change and one renewal have logs/user observations in `build/resume-review-20261105/single-pc-*.json`; these do not complete the two-PC procedure |
| Available machines | User can prepare **one PC**; current game availability/identity must be freshly checked before native investigation |
| CI preference | User requested **no remote for now**; keep verification local. Remote CI is deferred, not a current prerequisite |

## 1. Component organization

- [x] Initialize Git and protect keys, configured access, saves/databases, captures
  and generated packages. No private state is staged or committed.
- [x] Separate shared native support, explicit production client entry/session
  orchestration, vehicle runtime, audio preflight and diagnostic commands. Preserve
  native/PIC ABI and cleanup policy. Single-translation-unit composition remains.
- [x] Separate production launcher/client from synthetic research fixtures/builds;
  preserve compatible research/trainer entry paths and staged probes.
- [x] Define launcher/client/server/protocol/release ownership; canonical optional
  services live under `server/services/`, release tooling under `release/` with
  compatibility wrappers. See [component boundaries](docs/component-boundaries.md).

## 2. Standalone server and clear configuration

- [x] Headless standard-library server with explicit start/stop/status/logs,
  graceful shutdown, and server lifetime independent of player/launcher departure.
- [x] Strict versioned legacy/authenticated configuration, documented examples,
  defaults, restart rules, paths, world rules, private access and owner-local
  administration boundary. Unsupported remote administration is not advertised.
- [x] Offline validation and private setup command generating two distinct player
  credentials in a **new** directory; existing configuration is never overwritten.
- [x] Authenticated server owns slots, membership, AI/spawn revisions and stop
  policy independently of peer 1. Configuration is authoritative and persists
  separately from optional profile/economy data. Native application remains gated.
- [x] Separate server download and owner guides for Windows/Linux runtimes,
  local/dedicated hosting, UDP ports, NAT/firewall, service operation and recovery.
  See [setup](docs/server-setup.md) and [server guide](server/README.md).

## 3. Launcher and dependable sessions

- [x] IPv4/ASCII hostname connections, saved endpoints, bounded status queries,
  endpoint-bound credentials and independent local-server controls.
- [x] Provisioned stable player identities, authenticated admission, assigned
  slots, protocol/game-build checks, rate limits, expiry, revocation and renewal;
  no player slot or shared legacy room key grants administration.
- [x] Authenticated capability agreement before native creation; explicit
  incompatibility/timeout, bounded retries, cancellation and proved-slot cleanup.
  Current clients require world control + renewal; no auth-to-legacy downgrade.
- [ ] **Two PCs:** current candidate join/leave/rejoin, pause/loading, model
  changes, two renewals per admission, peer handoff, server restart/stop, interrupted
  joins and 60-second cleanup survival. Preserve loss/reorder/duplicate/stale-session
  fixtures; run the [35-minute live procedure](docs/live-acceptance.md).
- [ ] **Platform/network acceptance:** Windows controller/ACL/runtime, Linux visual
  GUI flow and real Internet access/recovery. Actual isolated Linux bridge/service
  and native DNS fixtures pass; they do not replace these observations.

## 4. Native server progress and shared gameplay

- [ ] **Server account and native pause header — ACTIVE:** use server-owned
  money, XP/level and owned-car instances. The existing top-right pause username
  and balance must show the server account. Authenticated
  gameplay-to-ledger mapping, server-approved name/level, persistent namespace,
  HTTP account endpoint, authenticated binary snapshots and client polling are
  implemented. The native header adapter builds behind a diagnostic gate.
  Packaged pause TopBar bindings and typed native property callbacks are now
  identified: PlayerBarDataSource.Credits and UserProfile.FormattedGamertag;
  nested level uses XP converters. Deferred UI dispatch, synchronous property
  notifications and retained callback cleanup are traced; native refresh would
  overwrite one-time UI assignments. Fixed live descriptors match. Portable and Windows ABI/ownership fixtures pass;
  live name/money and leave restoration now visually pass. A server-priced
  25,000 debit updated the native header once; retry idempotency and forged-price
  refusal passed. Native level3 now also visually passes using public-curve
  presentation mapping; original level6 returns on leave and all four getters
  restore. Two stock-level trials stayed alive. The earlier converter-table
  experiment that exited the old game is quarantined. Default enablement and
  purchase/garage integration remain. Server garage pages and the C complete-
  revision cache now pass focused tests (capability8; session/nonce/revision
  guards and2second expiry). Existing garage-page ownership is verified through
  the typed event registry; portable C lookup tests pass. Native list filtering
  now passes the explicit experimental preview lifecycle in FH6: one Hammer,
  connected close/reopen, Get In Car/server admission, stale withholding and
  within-session recovery, auth expiry, reconnect, and disconnect-open/close/reopen.
  All58 native rows and original descriptors return after cleanup. Captured expiry
  AV came through a NULL binding validator; stale account XP now returns native
  numeric0. Focused regressions pass after live proof. Default loading remains off;
  use explicit --garage-ui preview. Native purchase interception/confirmation and server-priced debit now pass live;
  absent-template delivery and native ownership/count replacement remain unfinished.
  See [native garage status](docs/native-garage-presentation.md).
  See [selected direction](docs/server-economy.md).
- [ ] **Authoritative purchases and vehicle ownership:** route purchase/reward
  intents through server validation and idempotent receipts; enforce owned car
  instances before admission/use and recover safe native delivery/selection.
  Authenticated owned-instance selection and per-pose relay validation now pass
  tests and live preview: unowned3176 is403, server-priced25,000 purchase grants
  one instance, header becomes98,456, running client becomes Car authorized.
  Revocation/storage failure withdraw remote cars; forged price and repeat debit
  checks pass. See [owned-car admission](docs/owned-car-admission.md).
  Local saves, native balance values and displayed nicknames never grant assets.
  Native purchase interception now passes live for existing templates: browser,
  paint and confirmation show25000; two native purchases commit once, refresh
  header/garage, and selected Giulia loads with ownership authorization. Cancel,
  confirmation after disconnect, native wallet/58-row restoration and adapter
  cleanup pass. Authenticated purchase cap16, stable-namespace durable journal and
  47 focused Python tests plus actual Windows fixture pass after live proof.
  Extra-copy native rows/commands and exact same-model A→B instance selection now
  pass live and focused post-proof regressions. Missing-model delivery and native
  ownership replacement remain open.
- [ ] **Optional native profile replacement — DEFERRED:** retain the
  [investigation and A->A feasibility gates](docs/session-profile-transition.md)
  as evidence. Whole-profile/Xbox switching is no longer a required solution.
  Do not continue generic lifecycle scans or activate legacy snapshots as proof
  of server authority. Native ownership contracts still apply if native
  profile/garage mutation is later required.
- [ ] **World acceptance:** first-player solo spawn, AI before/after peer departure,
  permission/persistence/late join, pause/loading/cancel/lease cleanup and published
  tire marks on both PCs. [Solo route](docs/solo-server-spawn.md) is implemented;
  actual new-candidate behavior remains unverified.
- [ ] **Shared NPC/destruction implementation:** stable entity/prop identity,
  simulation ownership, interest areas, handover, native create/remove/break APIs,
  deduplication, streaming and late-join state. Local pointers/slots/ancestry are
  never cross-PC identity. See [world sync](docs/world-sync.md).
- [ ] **Subsequent gameplay implementation:** collision authority, races/events,
  customization and higher capacity behind separately verified contracts. Scope is
  [specified](docs/gameplay-release-scope.md); implementation is not complete.
  Keep tire/impact audio trials and uncertain wheel behavior behind core goals.

## 5. Release and owner operations

- [x] Pinned clean build/toolchain, local source/native checks, configured CI,
  receipts bound to source/exact binaries and strict matching artifact gate.
- [x] Versioned component migrations, consistent WAL backup/new-path restore,
  isolated upgrade/rollback rehearsal and actual restored current HTTP service
  revision/receipt tests using synthetic data. No active player DB was migrated.
- [x] Bounded structured logs/status, filtered diagnostic export, concrete repair
  guidance and [support/evidence matrix](docs/support-matrix.md).
- [ ] **Real deployment recovery:** isolated candidate cutover and prior-release
  rollback on target platforms, explicit credentials/configuration paths, normal
  service stop and no simultaneous mixed-version writers. Current-binary storage
  restoration is verified; older-binary compatibility remains a separate gate.
- [ ] **Signed generic delivery:** preserve immutable launcher/helper releases,
  matching signed server/client artifacts and upgrade compatibility. Require live
  gates before signing/publication; keys stay outside source/packages. No real
  signing, feed update or publication has been performed by these previews.

## 6. Product expansion — research and plan with the user

These are planning tasks, not authorization to implement or deploy the proposed
features. Use the user's FiveM server-browser screenshot as a visual reference;
feature parity and higher player capacity are not established by a UI redesign.
Bring findings, options, dependencies and a phased recommendation back for joint
planning before implementation. Keep existing release/acceptance gaps visible.

- [ ] **Player launcher, server browser and directory architecture:** plan a
  FiveM-inspired server list with preferred/favorite servers, search, filters,
  server details and connection flow. Define server-configurable title,
  description and icon, their validation/public metadata contract, and compatible
  config/protocol migrations. Make the launcher the end-player app for discovering
  and joining servers; define a separate server distribution and owner/admin
  workflow independent of launcher/game lifetime. Compare a user-hosted central
  master directory with alternatives such as LAN discovery, direct addresses,
  curated lists or federated directories, including what each can discover.
  Research registration/heartbeats, endpoint verification, stale-list expiry,
  public/private listing, search/filter data, abuse controls, privacy, outages,
  operating cost and hosting responsibility. Deliver launcher wireframes, an
  architecture/options comparison and a phased implementation/acceptance plan;
  decide the directory hosting model together before provisioning anything.
- [x] **Launcher-only fast startup (local build, 2026-11-09):** skip logo/video actors, use native sign-in/Continue, and load outside the house into drivable free roam. Live-verified through the installed desktop shortcut; direct Steam startup remains normal. Regression command: `make startup-native-check`.
- [ ] **Faster startup and direct server join:** research whether launching the
  game from a selected server can reach that server directly, skipping intros,
  title-screen confirmation and other unnecessary startup steps where supported.
  Inspect the existing Steam/Proton/Windows launch handoff and verify available
  launch arguments, native startup states and readiness signals; distinguish
  supported options from unproven reverse-engineering paths. Preserve Xbox Solo
  startup/profile ownership, required sign-in and safe cancellation/rollback;
  do not automate game keyboard/mouse input under the current constraints.
  Compare full direct join with partial speedups, measure baseline startup phases
  when testing resumes, and identify feasibility, platform/build dependencies and
  blockers. Deliver options and a staged plan with explicit fallback behavior;
  intro skipping alone must not be described as direct server join.
- [ ] **Server modification SDK — research and joint roadmap:** plan an SDK for
  custom cars, custom mapping, markers, events and future extensions. Inventory
  verified native capabilities and missing APIs separately for each feature;
  distinguish using existing game assets from importing new cars/maps. Research
  server scripting/runtime choices, API and event contracts, authoritative state,
  client/server boundaries, resource manifests, dependency/version compatibility,
  asset download/cache/distribution, permissions/isolation, resource lifecycle,
  cleanup and developer tooling/documentation. Include asset format/toolchain,
  game-build maintenance, content distribution rights and operational constraints
  in the feasibility assessment. Deliver a feature/dependency matrix, architecture
  options, a proposed smallest useful SDK and phased milestones with realistic
  effort ranges and acceptance criteria. Treat this as a substantial separate
  project; choose scope and priorities together before SDK implementation.

## Working constraints and next actions

Normal startup/Solo stays Xbox. Do not substitute the experimental startup-wide
provider for runtime switching. Trainer stays independent (F6/F8); its scalar
accessors do not confer multiplayer authority. The user performs game keyboard/
mouse input. Never force-terminate a helper owning callbacks, cars or allocations.
Live checks remain paused; the next-action list below is a backlog, not an
instruction to restart them automatically. Section 6 research/planning does not
authorize signing, publication, directory deployment or game-state changes.

1. Follow the selected server-account/UI direction in docs/server-economy.md.
   Pause-header binding discovery is complete in packaged XAML and typed native
   reflection. Deferred UI execution/cleanup is traced. Next locate the live
   source and implement scoped presentation plus authenticated account mapping;
   reject late-session/stale-revision updates on the UI apply path. Use existing evidence and bounded read-only
   code/asset inspection; no native setter, save swap or UI hook is proved ready.
   General profile-reload research is deferred. Existing release receipts predate
   research-tool edits; no current native UI/economy capability is attested.
2. Use matching **unsigned preview.7** packages and its new empty schema-2 record
   for acceptance. Fresh pinned source/native receipts and artifact review pass;
   repeat them if source or candidate binaries change.
3. Run single-PC manual observations when their native prerequisites are verified;
   obtain a second PC for the explicitly two-PC gates. Do not auto-attest passes.
4. Complete remaining native implementation and target-platform/recovery tests;
   retain explicit missing requirements rather than checking them off from models.
5. Review signed delivery only after its required gates. Keep CI local according
   to the user's preference; do not configure/push a remote without a destination.
