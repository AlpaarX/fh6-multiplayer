# User-driven authenticated live acceptance

```sh
python3 tools/acceptance.py init --record /tmp/fh6-live-record.json --run-id auth-two-pc --build build/fh6-client.exe
```

This creates an empty evidence record and fingerprints the explicitly named
production helper. It starts no game, server, helper, or network connection.
Use the actual helper binary launched on both PCs; the example build path is
correct only when that is the candidate being tested. This run is **pending**
until the user performs the observations below and supplies the matching logs.
No live pass is claimed by the synthetic collector tests.

## Prepare the candidate

Use the reviewed authenticated candidate on two physical PCs and one configured
protocol-2 server. Verify the helper's SHA-256 on both PCs matches the record;
launcher build labels alone are insufficient if they do not identify the same
helper bytes. The collector can fingerprint one supplied binary but cannot prove
which binary ran on another computer. Record that comparison explicitly.

Use the documented authenticated setup in [dedicated-server.md](dedicated-server.md)
and [launcher-sessions.md](launcher-sessions.md). Provision separate player
identities privately. For this isolated acceptance case, the server's AI policy
must disable AI from startup. Do not change existing active production settings
or saves to prepare the test. Profile startup stays Xbox. Solo spawn is newly
implemented and additionally needs the user-operated checks described in
[solo-server-spawn.md](solo-server-spawn.md). The five-check report below covers
the authenticated session case; it does not independently certify solo placement.

Preserve one complete helper log per admission and a separate complete server
stdout log. A reconnect produces a new helper log: supply it separately. Do not
concatenate admissions or count renewals across them. Never send credentials,
private registries, INI files, signing keys, or arbitrary recordings to the
collector; it reads only paths explicitly supplied by the operator.

## Current record and capability evidence

New `init` commands create strict **schema-2** records. They explicitly require
capability version 1, world-control transport and authorization renewal:

```json
"required_capabilities": {"version": 1, "world_control": true, "authorization_renewal": true}
```

This requirement does not add a manual attestation or record an observation.
For every supplied client admission, including PC B's later reconnect, the actual
helper must log exactly this agreement immediately before its `NETWORK_READY`:

```text
NETWORK_CAPABILITIES version=1 world_control=yes authorization_renewal=yes
NETWORK_READY peer=1 ... authenticated=yes
```

The second line above is abbreviated; preserve complete original logs. The
collector uses the original line positions and exact approved fields. A valid
marker from an earlier attempt or another reconnect cannot certify this
admission. Missing or stale agreement remains **pending** even if the other
machine markers and manual observations are present. An explicit wrong version,
missing feature, malformed agreement, duplicate agreement, or agreement after
readiness is **fail**. The marker establishes logged protocol support only;
it does not prove native gameplay, physical PCs or which helper actually ran.

Existing schema-1 records remain readable and can still report their original
scenario. Those reports retain schema 1 and explicitly say
`capability_evidence: not-required-by-schema1-record`; they do not establish the
new candidate's capability requirement. Do not edit an old record into a current
candidate or silently reinterpret it. Initialize a new schema-2 record against
the exact new helper bytes. Schema-2 requirements cannot be disabled or changed
into a different version through the attestation CLI.

## Bounded live case

Allow 35 minutes including preparation. The user performs every game/launcher
keyboard or mouse action. The collector never automates those actions.

1. **PC A alone — 30 seconds.** Start the isolated server and connect PC A through
   the launcher. Before PC B joins, verify PC A's helper logs
   `WORLD_POLICY_LOCAL flags=1 status=1` and visually confirm traffic/Drivatars
   are absent. Keep PC A alone for at least 30 seconds. If native status is
   unsupported/failed, record failure and use ordinary disconnect/cleanup.
2. **Two-PC join and driving — 2 minutes.** Join PC B using its own provisioned
   identity. Confirm both PCs see and follow the other player's car. Each helper
   must log the capability agreement immediately before authenticated
   `NETWORK_READY`, then `NETWORK_PEER_JOINED`, and
   `SPAWN_READY verified=yes`; the server must report membership 2. These machine
   markers do not prove that two physical PCs or visual driving were observed.
3. **Renewal, pause, and loading — up to 20 minutes.** Keep both admissions alive
   continuously. During that period, pause/resume one game, and perform a normal
   user-controlled loading/car transition on one PC. Confirm input/UI resumes and
   movement returns; preserve a `NETWORK_LOCAL_UNAVAILABLE waiting=yes` followed
   by `NETWORK_LOCAL_READY` in a supplied log. Some pauses alone do not make the
   local player unavailable, so pause by itself cannot satisfy loading evidence.
   Each PC must log at least two `NETWORK_AUTH_RENEWED native_session=preserved`
   events in the same admission, normally around 9 and 18 minutes. Observe at
   least 1,080 seconds continuously and confirm no visible renewal interruption.
   If the second renewal is missing at 20 minutes, do not wait indefinitely:
   record the missing/failed observation and proceed to graceful cleanup.
4. **Peer leave and return — 2 minutes.** After both long admissions have two
   renewals, disconnect PC B normally. Keep PC A alone for another 30 seconds:
   AI must stay disabled, the server must remain running, and PC A must keep its
   admission. Its log must show peer departure then `NETWORK_WAITING`, without
   policy restoring to flags 0 before server stop. Reconnect PC B, preserving its
   new log separately, and confirm the car returns. Renewals from the new log
   cannot substitute for two renewals in PC B's earlier uninterrupted admission.
5. **Server stop and survival — 60 seconds after cleanup.** With both PCs
   reconnected, stop the server through its normal console/service stop action.
   Resume both games if pause/loading prevents native cleanup. Wait for both
   helper logs to report `SESSION_EVENT server-stopped` and then
   `SESSION_EVENT session-stopped`. Every resource-owning car cycle must have a
   later successful `SPAWN_RESULT mode=6` with ready/removed/original code/original
   callback/allocation released all `yes`, plus a successful logged survival
   check. The normal helper may log only a one-second watch: independently
   observe both games surviving 60 seconds after final cleanup, with proxy cars
   gone and normal AI spawning restored. Do not kill a helper that still owns
   native resources. Missing completion remains pending; a crash, failed
   restoration, or failed native status is a failure.

If a stage fails, use normal Disconnect/server stop and keep games updating until
native cleanup completes. Do not force-terminate helpers to meet the timer. A
bounded observation window never overrides native resource ownership.

## Record only observations actually made

The record is strict versioned JSON; current records are schema 2 as described
above. The CLI accepts only five check names;
there are no automatic confirmations or free-text fields that could leak keys.
The `pass` values below are examples to run **only after the described checks
have actually passed**. Use `--result fail` for a failure, or leave a check absent
(or record `pending`) when it has not been observed.

| Check | Explicit user observation | Minimum `--seconds` for pass |
| --- | --- | --- |
| `two_pc_build_and_driving` | Two physical PCs, matching actual helper SHA-256, both directions of visible driving | 0 |
| `renewals_no_disruption` | At least two renewals on each uninterrupted admission; no visible interruption | 1080 |
| `ai_while_alone` | AI disabled before first peer joins and preserved after peer leaves; both alone periods observed | 30 for each alone period |
| `pause_and_loading` | User performed pause/resume and loading; game/UI/movement recovered | 0 |
| `cleanup_survival` | Normal server-stop cleanup, proxies removed, AI restored, both games survive afterward | 60 |

For the AI check, `--seconds` is the shorter of the two observed alone periods.
Durations are manual attestations: ordinary logs lack timestamps sufficient to
prove these observation intervals. ISO UTC recording timestamps do not prove
how long the game ran.

```sh
python3 tools/acceptance.py record --record /tmp/fh6-live-record.json --check two_pc_build_and_driving --result pass
python3 tools/acceptance.py record --record /tmp/fh6-live-record.json --check renewals_no_disruption --result pass --seconds 1080
python3 tools/acceptance.py record --record /tmp/fh6-live-record.json --check ai_while_alone --result pass --seconds 30
python3 tools/acceptance.py record --record /tmp/fh6-live-record.json --check pause_and_loading --result pass
python3 tools/acceptance.py record --record /tmp/fh6-live-record.json --check cleanup_survival --result pass --seconds 60
```

Do not run these as a bulk preparation step. `record` updates only the explicitly
named evidence record; it neither checks nor changes the running game. Corrections
replace that check's attestation. Keep the original logs for investigation.

## Collect matching logs without exposing their contents

Copy complete logs from both PCs to the operator machine using the user's normal
file-transfer method. Supply each original helper admission separately, including
PC B's long run and its reconnect. Substitute real paths below:

```sh
python3 tools/acceptance.py report \
  --record /tmp/fh6-live-record.json \
  --client-a-log /path/copied/pc-a-session.log \
  --client-b-log /path/copied/pc-b-long-session.log \
  --client-b-log /path/copied/pc-b-reconnect.log \
  --server-log /path/copied/server.log \
  --output /tmp/fh6-live-report.json
```

Reports contain allowlisted event names, bounded numeric/boolean fields,
per-source ordinal IDs, line numbers, byte counts, and SHA-256 fingerprints.
Capability summaries retain only their version and the two allowlisted feature
booleans. Reports omit input paths, raw lines, server addresses, native pointers, registry
identities, arbitrary JSON fields, room keys, and tokens. The original inputs
are read-only; the named output must be new and is never overwritten. The record
contains the run ID, helper hash, UTC timestamps, and explicit attestations.

Each check needs both matching machine evidence and its manual attestation.
Missing logs, absent stages, missing native cleanup, or missing observations are
`pending`. Explicit native failures, authentication expiry/refusal, legacy mode,
fixture markers, mixed admissions, duplicate source logs, overlapping assigned
slots for the two client roles, native events outside their admission, or contradictory AI
restoration before server stop are `fail`. A successful earlier cleanup cannot
certify a later resource-owning cycle. Two renewals from separate admissions
cannot be added together. Server membership does not identify physical PCs.

Exit codes: **0 pass**, **1 fail**, **3 pending**, **2 invalid input/output**.
Running `report --record ...` with no log arguments deliberately produces a
pending report. Logs are not cryptographically attested; a report combines
supplied logs with user testimony and does not independently certify their origin.
The procedure does not establish arbitrary Internet readiness or full multiplayer
acceptance beyond this named candidate and scenario.

## Collector verification

```sh
python3 -m unittest tests.test_acceptance -v
```

Tests use isolated synthetic files to exercise successful collection, missing
manual/timing evidence, readmission counter isolation, stale/failed cleanup,
legacy and fixture refusal, auth expiry, AI-policy contradiction, strict record
schema, capability agreement per admission/reconnect, historical schema-1 scope,
file/line bounds, privacy filtering, and read-only CLI behavior. A passing
collector test is not a live acceptance result. The real two-PC run remains open.
