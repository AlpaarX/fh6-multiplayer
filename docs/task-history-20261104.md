# Historical task snapshot — superseded

Current status is [TASKS.md](../TASKS.md). This preserves the detailed earlier
checklist and implementation notes before the completion audit.

---

# Multiplayer tasks

Updated 2026-11-04. This is the canonical current backlog. PICKUP.md records
implementation details and evidence; WORK_IN_PROGRESS.md and investigation guides
contain historical states that may be superseded here.

## Product goal

Deliver a multiplayer platform with a player launcher and a standalone server,
similar in deployment and administration to FiveM/SA-MP. Players can host a server
on their own computer or run it on a dedicated machine. Hosting must not require
the launcher, a running game, a graphical desktop, or a connected host player.
The launcher can offer a convenient way to start the same standalone server.

The server owner controls configuration, access, world rules, spawn, and server
progress. The first release may retain the current two-player limit; higher
capacity must be explicitly implemented and verified. FiveM/SA-MP describes the
product direction, not a promise of their scripting APIs or feature parity.

## Earlier delegated implementation — historical first passes

One worker owns each milestone. Milestones depend on shared contracts, so parallel
work does not imply independent completion. Only check off tasks after their
implementation and acceptance evidence have been reviewed.

| Milestone | Worker | Dispatch status | Integration dependency |
| --- | --- | --- | --- |
| 1 — Component boundaries | milestone_1 + milestone_3 | Production client/launcher boundaries verified | Lifecycle decomposition remains; services relocated |
| 2 — Standalone server | milestone_2 | Authenticated admission/control tested | Native live acceptance and independent spawn remain |
| 3 — Launcher and sessions | root + milestone_1 | Authenticated mode/assigned slots/renewal tested | Local hosting implemented; live acceptance remains |
| 4 — Profiles and gameplay | milestone_4 | Dedicated AI/spawn control tested | Runtime profiles need native APIs; solo placement awaits live acceptance |
| 5 — Release and operations | milestone_5 + root | Credential-free client/server previews verified | Pinned clean builds/gate implemented; signing/live acceptance remain |

## Current delegated run — remaining areas

User requested a separate subagent for each remaining area. All five assignments
have delivered and integration review is complete. Native implementation and live
acceptance are tracked separately.

| Area | Worker | Dispatch status | Acceptance boundary |
| --- | --- | --- | --- |
| Launcher hosting | milestone_3 | Implemented; lifecycle and native DNS fixtures pass | Windows ACL/runtime and Linux GUI service acceptance pending |
| Spawn while alone | milestone_1 | Implemented; fixtures reviewed | User-driven native acceptance remains |
| Live acceptance | milestone_4 | Harness/procedure verified; live run pending | User performs actual game input |
| Profiles/economy | server_profiles | Canonical services/versioned migrations tested | Native profile/economy integration unimplemented |
| Release readiness | release_readiness | Clean pinned container/native checks and strict artifact gate pass | Remote CI, signing/publication and upgrade acceptance pending |

Current verified candidate: **0.1.0-preview.6**, unsigned/unpublished. Clean pinned
container: **242 tests total, 238 passed, 4 opt-in skipped**; native build/fixtures
and matching artifact review gate pass. Root separately ran the actual native DNS
fixture in an isolated Proton prefix and actual Linux bridge/transient-service
integration with a temporary loopback server. No live gameplay is inferred.

- Client: `build/client-releases/fh6-client-0.1.0-preview.6.zip`
- Server: `build/server-releases/fh6-server-0.1.0-preview.6.zip`
- Receipts and clean binaries: `build/setup-review-20261104/`; gate: `build/setup-review-20261104/review-gate.json`
- Live evidence: `build/acceptance/preview6-record.json` and `preview6-pending.json`
  remain **PENDING**, with no logs or manual attestations supplied.

## Operations and lifecycle continuation — 2026-11-04

Three separate workers delivered diagnostic export, isolated upgrade rehearsal,
and client entry extraction; root reviewed and integrated all three.

- [x] Ship `python3 -m server.diagnostics`: bounded allowlisted log summary,
  redacted private fields, observed runs/player counts and fixed repair actions.
  Seven tests pass, including real temporary server logs. Included in server ZIP;
  extracted-package CLI independently checked. See [diagnostics](../docs/server-diagnostics.md).
- [x] Add `python3 -m release.upgrade_rehearsal`: new private backup/candidate/
  rollback files, committed WAL snapshot, migration/data preservation and restore
  verification. Eight tests pass. No deployment/older-binary compatibility claim.
  See [upgrade policy](../docs/server-upgrades.md).
- [x] Remove production dependency on historical `spawn_once.c`. Explicit client
  entry/session orchestration now composes shared vehicle runtime; research entry
  stays a compatibility wrapper. Deeper backend decomposition remains.
- [x] Verify actual Linux bridge -> transient service lifetime/status/graceful stop
  using a temporary loopback server. Opt-in systemd integration passed separately;
  no persistent unit installed. Visual GUI and Windows checks remain.

## Configuration and backend continuation — 2026-11-04

Three workers delivered private server setup, deeper client backend separation,
and the repaired skid research diagnostic. Root integrated and reviewed all three.

- [x] Add `python3 -m server.setup NEW_DIRECTORY`: private validated authenticated
  config, two distinct provisioned players, controller secrets and separate
  endpoint-bound credential files. Existing paths refused; no server/service
  started. Seven tests pass including real two-player UDP admission and actual
  launcher credential parsing. Extracted server ZIP setup/controller check passes.
  See [setup](../docs/server-setup.md).
- [x] Separate audio preflight and diagnostic commands from vehicle lifecycle;
  move synthetic vehicle/module fixtures into `tests/`. Native behavior preserved;
  production closure excludes tests. Client/research/trainer builds and isolated
  Proton module fixture/production refusal pass. Single-translation-unit linkage
  and deeper creation/presentation separation remain explicit limitations.
- [x] Repair the isolated skid probe without expanding production PIC layout.
  Dedicated staged callback supports local observation only; relocated callback,
  early command refusal and full staged executable build pass. Fixed offsets and
  32 KiB allocation preserved. See [diagnostic scope](../docs/skid-probe.md).
- [x] Add [support/acceptance matrix](../docs/support-matrix.md) separating offline,
  actual service, prior gameplay, Windows and current live candidate evidence.

The earlier skid diagnostic overflow is resolved. This repairs diagnostic
buildability only; it does not certify new tire-mark gameplay or two-PC behavior.

## Current constraints

- Normal startup and Solo use the existing Xbox profile. Joining must save/unload
  that runtime profile and load the selected server's profile; disconnect must
  save server progress and restore Xbox progress. **This transition is not
  implemented.** Do not substitute the experimental startup-wide save provider.
- The economy ledger/API/admin tools are tested, but native credits, XP, garage,
  purchases, and rewards are not integrated. Host-issued rewards come first;
  client snapshots must not become authoritative economic state.
- Legacy launcher hosting retains its embedded two-slot relay/loopback host.
  Schema-2 dedicated hosting now authenticates provisioned identities, assigns
  slots, and sends authenticated server-owned policy/spawn independently of peer 1.
  Native gameplay/live acceptance remains unverified. Spawn while alone now has
  a temporary verified CarModule callback route with relocated PIC/host fixtures;
  actual in-game placement still needs user-driven acceptance.
- Trainer remains independent software (F6 menu/F8 stop). Shared low-level code
  must not make trainer features part of the multiplayer authority model.
- User performs all game keyboard/mouse input. Preserve native resource ownership
  and graceful cleanup; never force-terminate a helper owning native resources.

## Milestone 1 — Establish component boundaries

Goal: make the existing implementation maintainable before changing deployment.

First pass: Git initialized without staging/commits; private files ignored.
Shared native support and session orchestration are extracted. `make client`
builds a fixture-free production helper; independent build/dependency/native
fixture checks pass. Production now composes shared vehicle runtime and explicit client entry/session
headers directly; `spawn_once.c` is a research wrapper. Deeper backend separation
remains. Canonical profile/economy services live under `server/services/`. Second pass adds a fixture-free production
launcher (`make launcher-production`); research self-tests remain separate. See
[component boundaries](../docs/component-boundaries.md).

- [x] Establish version control for this source tree. First exclude release keys,
  player capabilities, room secrets, runtime databases/state, generated packages,
  and raw captures; retain curated regression fixtures. Preserve all existing
  files and evidence; do not reset or delete working data.
- [x] Extract shared process access, validation, memory, and callback support from
  `spawn_once.c -> airbreak.c -> move_once.c -> native_probe.c` into explicit
  modules. Preserve behavior and native/PIC ABI; keep existing tool entry points
  working while callers migrate.
- [ ] Separate client lifecycle orchestration from vehicle creation, transport,
  presentation, and diagnostic modes. Give the production client a clear entry
  point instead of relying on the historical `spawn_once.c` identity.
- [x] Separate production and research/test build targets. Remove production
  dependencies on test fixtures where practical; keep native relocation,
  ownership, unload, and launcher self-test coverage available independently.
- [x] Define ownership across launcher, client, server, protocol, release tools,
  and research tools. Keep useful subsystem folders; group profile/economy
  services under `server/` and packaging under `release/`, preserving compatibility
  wrappers for existing scripts and services.

Acceptance: launcher/client still build and existing relevant fixtures pass;
normal LAN behavior and graceful cleanup remain unchanged. Source-only checks
must work without a game installation where their dependencies allow it.

## Milestone 2 — Standalone server and configuration

Goal: run the same server on a player's PC or a headless dedicated machine.

First pass: `python3 -m server` runs a standalone standard-library Python server;
validated INI config, status, shutdown, both remote slots, and source packaging
are tested. Legacy clients still cannot apply dedicated policy. Second pass adds
schema-2 provisioned per-player authentication, assigned slots, authenticated
payloads, revocation, and repeated server-owned AI/spawn control with ACKs.
Twelve focused authentication tests include real two-client UDP traffic.
Owner administration remains local config/registry editing; no remote admin API.
See [server setup](../server/README.md) and [protocol contract](../docs/admission-protocol.md).

- [x] Extract the production relay into an independently runnable server with
  explicit start/stop, logs, graceful shutdown, and no GUI/game dependency.
  Select and document supported server runtimes and Windows/Linux build targets.
- [ ] Move spawn persistence, AI/world policy, session membership, and server-stop
  behavior out of the host game client. Replace peer-1/loopback host privileges
  with server-issued roles and authenticated administration; a dedicated server
  must work when all game clients are remote.
- [ ] Define one versioned configuration schema and ship a documented example.
  Cover server name, bind/public address, game/service ports, supported capacity,
  access/password policy, spawn, AI rules, persistence paths, logging, and admin
  credentials. Keep credentials out of public status responses and examples.
- [x] Implement startup configuration validation and an offline config-check
  command. Reject unknown/invalid values with field-specific errors; document
  defaults, command-line overrides, restart requirements, and data locations.
- [x] Package a server-only distribution and document local hosting, dedicated
  hosting, required ports, NAT/firewall setup, service operation, backups, and
  upgrades. Keep client and server downloads separate.

Acceptance: start a server from a clean example config on a machine with no game
or launcher; connect both existing clients remotely; the server remains alive
when either player leaves. Invalid config fails before accepting connections.

## Milestone 3 — Launcher and dependable sessions

Goal: let a player install, choose a server, connect, and recover from disconnects.

First pass: eight favorites/recent endpoints, bounded asynchronous public status,
and explicit legacy slots 1/2 are implemented. Eight focused tests, native build,
and existing launcher self-tests in an isolated Proton prefix pass. Second pass
adds explicit authenticated mode, endpoint-bound credential loading, server-issued
slots and a protocol/game-build handshake before native allocation. The actual
C transport interoperates with the Python server over UDP. No fallback from auth
to legacy occurs. Automatic authorization renewal is now implemented and tested,
including dropped/duplicate replies and multiple original lease boundaries.
Hostname resolution and local server controls are implemented and fixture-tested;
new user-driven visual/two-PC acceptance remains. See
[launcher sessions](../docs/launcher-sessions.md).

- [ ] Define a versioned client/server handshake and capability negotiation.
  Check game build and protocol compatibility before native creation; explain
  mismatches clearly. Preserve legacy packet support only where explicitly tested.
- [x] Add direct address connection, saved favorites/recent servers, and a bounded
  server-status query for name, player count/capacity, version, and access rules.
  A public server directory is deferred until direct connection works reliably.
- [x] Add optional local hosting controls that launch the standalone server with
  a selected config. Distinguish managing a local server from leaving a session;
  expose server logs and configuration errors through clear launcher messages.
- [ ] Implement stable player identity and authenticated admission appropriate
  for Internet hosting, server/player/admin role separation, request limits,
  session expiry, and revoked/banned-player handling. The shared LAN room key
  and a claimed peer ID must not grant administration.
- [ ] Complete join/leave/rejoin, loading, pause, model changes, timeouts, server
  restart, and interrupted-join handling. Separate replaceable pose traffic from
  reliable lifecycle/control state; verify loss, duplication, reordering, late
  joins, and stale sessions without leaking native resources.

Acceptance: two PCs can join by address, leave, reconnect, and handle a server
restart with clear status and safe native cleanup. Run a real Internet test;
LAN or loopback results alone do not establish Internet readiness.

## Milestone 4 — Server progress and shared gameplay

Goal: give each server persistent, isolated progress and coherent world rules.

First pass: profile admission now refuses unreadable state and malformed
requirement flags; 25 focused profile/economy/admission tests pass. Native runtime
switching is still unimplemented because save/quiesce/unload/load/restore APIs
are unverified. No server startup mode was enabled. See the
[transition contract and capability gaps](../docs/session-profile-transition.md).

Dedicated control second pass: authenticated epoch/revision/local-stream state
feeds the existing native AI/placement paths. Both slots, policy retention after
peer departure, pause/deferred status, and server lease/stop cleanup are tested
with compiled native headers. Solo placement now temporarily observes the verified
CarModule post-physics route, drains before remote takeover, and captures placement
completion before releasing the mapping. Relocated PIC and host-race fixtures pass;
actual game placement remains unverified. See
[dedicated control](../docs/dedicated-control.md).

- [ ] Investigate and implement the native runtime profile save/unload/load
  transition required for Xbox Solo -> server -> Xbox Solo. Define failure
  rollback and disconnect behavior before enabling it. Do not claim completion
  from save-provider fixtures or startup-only profile selection.
- [ ] Connect server-approved ledger receipts to verified native credit, XP,
  inventory, purchase, and reward APIs. Preserve atomic/idempotent transactions,
  reject economic actions while unavailable, and prevent arbitrary save uploads
  from replacing authoritative economic state.
- [ ] Complete dedicated-server spawn and AI-policy configuration, permission,
  persistence, late-join, and pause/loading behavior. Verify existing AI controls
  and published tire-mark transport on both PCs before marking them confirmed.
- [ ] Implement shared NPC traffic with explicit simulation ownership, interest
  areas, handover, late joining, and cleanup. Implement destruction only after
  stable cross-client prop identity and a verified native replay path exist;
  preserve broken-object state across streaming and late joins.
- [ ] Specify the next gameplay release: vehicle collision authority, races/events,
  customization, and higher player capacity. Implement each behind a bounded,
  independently verified scope. Keep tire/impact audio and uncertain wheel
  presentation deferred until the core session and server goals are met.

Acceptance: Xbox progress survives join/disconnect and failures; server progress
persists under the correct server/player identity. Claim shared gameplay only
when its native behavior is confirmed on separate PCs, not merely in fixtures.

## Milestone 5 — Reproducible release and operations

Goal: distribute supported client/server releases that owners can operate.

Pinned clean Docker builds, exact dependency inventory, source/native receipts,
credential-free matching client/server previews, strict artifact review gates,
canonical service packaging, and numbered transactional storage migrations are
implemented. See [release readiness](../docs/release-readiness.md) for current exact
results and [release operations](../docs/release-operations.md) for operator commands.
GitHub CI configuration is present; a remote workflow run has not been observed.
Offline checks do not establish gameplay, Internet readiness, or signed delivery.

- [ ] Add a reproducible build environment and CI for protocol/unit/native
  fixtures, launcher/server integration, and supported platforms. Keep GPU and
  live-game checks explicitly separate; build success is not gameplay evidence.
- [ ] Preserve signed immutable launcher/helper releases; add versioned server
  artifacts and compatibility metadata. Gate publication on relevant checks and
  keep signing keys outside the source tree and downloadable packages.
- [ ] Define persistence schema migrations, consistent backup/restore, upgrade
  recovery, and graceful service shutdown. Test restoration into an isolated
  server without touching active player data.
- [x] Add bounded structured logs, session/error identifiers, health/status output,
  and privacy-filtered diagnostic export. Document common startup, port, version,
  permission, and disconnect failures with concrete fixes.
- [ ] Consolidate current architecture, setup, configuration, administration, and
  known limitations. Keep TASKS.md as the current backlog and move superseded
  status claims behind clear historical labels; publish a tested release matrix.

Acceptance: a new owner can build or download, configure, start, back up, upgrade,
and diagnose the server using the shipped instructions. Release reports name
build IDs and distinguish fixtures, local integration, two-PC, and Internet tests.

## Existing baseline — preserve during this work

| Area | Evidence and remaining qualification |
| --- | --- |
| Movement and presentation | Two-PC visibility/movement and the latency fix are user-confirmed. Remote model/native audio and wheel transport have dedicated code and fixtures; do not infer every presentation effect is visually/audibly confirmed. See [motion](../docs/smoothing.md), [audio](../docs/peer-audio.md), and [models](../docs/remote-models.md). |
| Social UI and maps | Names/chat, IDs/names/pings, backtick list, above-car labels, pause hiding, and both native maps are user-confirmed. Preserve saved names, colored notices, and Y/Enter/Escape controls. Map disconnect removal is fixture-tested. See [UI](../docs/frame-ui.md) and [maps](../docs/native-map.md). |
| Pause and cleanup | Local simulated-host join-while-paused/resume and disconnect cleanup passed with original callbacks restored, allocations released, and 60-second survival. Pause during an in-flight native load remains untested. [Evidence](../recordings/manual-pause-live-20261103-123704/audit-summary.json). |
| Spawn and AI policy | Join spawn works and host stays; user confirmed both PCs see each other after joining from at least 30 metres away. AI off/on removes/restores both categories; local integration passed, final two-PC policy confirmation remains. Verify spawn permissions/persistence and loading/pause behavior. See [AI](../docs/world-ai.md). |
| Tire marks and destruction | Tire marks published in `6c63b48d8992`; local replay user-confirmed. Simulated-host network integration passed eight frames/64 native submissions plus cleanup and survival; two-PC confirmation remains. Fence capture found 14 prop identities, but stable cross-PC identity and native destruction replay are unimplemented. See [world sync](../docs/world-sync.md). |

## Immediate next tasks

Implementation is complete for local hosting controls, hostname resolution, solo
placement route, acceptance evidence tooling, service relocation/migrations, and
pinned offline builds/review gates. These do not complete native gameplay or
profile acceptance. Keep normal Xbox startup and the two-player limit.

1. Run the [live acceptance procedure](../docs/live-acceptance.md) on two physical
   PCs (35 minutes), including two authorization renewals, AI before/after peer
   departure, pause/loading, server stop and 60-second cleanup survival. Separately
   verify [solo native placement](../docs/solo-server-spawn.md). User supplies inputs;
   empty acceptance records remain PENDING.
2. Verify Local server GUI on Windows (including ACL refusal/permissions) and the
   Linux transient service through the installed launcher bridge. Confirm server
   survival after launcher/player exit; run real Internet connectivity acceptance.
3. Trace native profile save/quiesce/unload/load/restore APIs read-only in the
   supported running game; implement rollback before enabling Xbox -> server ->
   Xbox switching. See [API gaps](../docs/profile-api-investigation.md). Then connect
   authoritative economy receipts to verified native APIs.
4. Finish deeper vehicle/presentation/diagnostic backend decomposition and unified
   configuration/service integration. Diagnostic export and isolated storage
   upgrade/rollback rehearsal are implemented; actual deployment and older-binary
   rollback compatibility remain unverified. Private authenticated setup and
   bounded research-probe repair are implemented; Windows runtime/ACL acceptance
   and native profile integration remain separate.
5. Observe remote CI and review the signed release only after required live gates.
   Sign/publish only when explicitly authorized. Higher capacity, shared traffic,
   destruction and race/event authority remain separately scoped future work.
