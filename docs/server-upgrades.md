# Storage upgrade and rollback rehearsal

```sh
python3 -m release.upgrade_rehearsal /path/to/owner-backup.sqlite3 build/upgrade-review-001 --component profiles --component economy
```

Run from the project root, with a real explicitly selected database and a **new**
output directory whose parent already exists. This source-checkout operator tool
is not included in the server-only ZIP. It starts no game/server/service and never
deploys a migration, replaces the source database, or changes server configuration.
Select only the components used by that database; repeat `--component` for a shared
profile/economy database. There is no automatic discovery of active player data.

The directory contains `backup.sqlite3`, `candidate.sqlite3`, `rollback.sqlite3`,
and `report.json`. All three databases contain private player data; keep them local
and outside source control/downloadable packages. POSIX output permissions are
directory 0700 and files 0600. On Windows choose an owner-protected location and
check its ACLs; this tool does not establish Windows ACL protection itself.

## What the rehearsal proves

The tool takes a consistent SQLite backup, including committed WAL transactions.
The source is opened read-only by SQLite; the database is never migrated or
replaced. A live source may keep changing after that snapshot, so its later state
is outside the result. SQLite may use its normal shared-memory sidecars when
reading an existing WAL database. An owner-created offline backup is the preferred
input for release rehearsals.

The candidate is restored into a new file and passed through the selected current
canonical component migrations. Every preexisting table's rows are compared using
internal type-aware fingerprints, including duplicate rows and BLOB snapshots.
Migration metadata is allowed to change. A fresh rollback copy of the untouched
backup must match the backup's logical schema and rows and pass SQLite integrity
checks. The report contains only fixed status fields, selected component versions,
and a backup hash; it omits player values, SQL, table names and input paths.

Exit **0** means migration/data preservation and backup restoration passed.
Exit **1** means the candidate migration was refused or changed existing rows;
the report still records successful restoration of the original backup. A later
component can fail after an earlier one succeeded, so a refused candidate may be
partly upgraded: never deploy it. Exit **2** means preparation, backup or verification
could not complete. Keep partial output for local investigation, select a new
directory for another attempt, and do not treat missing reports as success.
Existing output directories and databases are never overwritten.

This is a storage compatibility rehearsal for the current code, not a simulation
of an older server binary. It does not prove native save loading, profile switching,
HTTP/client compatibility, Windows ACL behavior, or complete deployment recovery.
Version 1 currently creates fresh storage or adopts the previously shipped exact
unversioned schema. Unknown/future schemas require the matching newer software;
the tool does not attempt speculative downgrade or repair.

## Operator upgrade policy

1. **Prepare separate releases.** Keep the current executable/source bundle,
   configuration, private credentials and compatibility metadata. Extract the
   candidate into another directory; do not unpack over the working release.
   Review its matching offline receipts and required live acceptance results.
2. **Create the recovery point.** Schedule a maintenance window. Use normal
   Disconnect and graceful server/service stop; let helpers finish native cleanup.
   Stop every writer to the selected profile/economy database before the final
   backup. Never copy only the main database file while a WAL writer is active.
   Use `python3 -m release.sqlite_backup backup SOURCE NEW_BACKUP` for a consistent
   copy. Preserve configuration and credentials separately in protected storage.
3. **Rehearse the exact backup.** Run the command above against that recovery point.
   Require exit 0 and report `migration: pass`, `existing_rows_preserved: true`,
   and `rollback: pass`. Retain the backup and previous release unchanged. Run
   application smoke checks against an isolated copy/configuration, never against
   the production database merely to test compatibility.
4. **Perform a controlled cutover.** Only after review, configure the candidate
   service to use a separately prepared data copy and explicit paths. Verify
   startup, stored progress, receipts, backup operation and normal stop. Rehearsal
   output alone does not authorize cutover. Keep old writers stopped and do not
   allow two server releases to write the same database.
5. **Roll back from the recovery point.** Gracefully stop the candidate and its
   writers. Restore the pre-upgrade backup with
   `python3 -m release.sqlite_backup restore BACKUP NEW_RESTORED_DATABASE`; choose
   a new path rather than overwriting failed data. Point the preserved old release
   at that restored copy using reviewed configuration. Never point old software
   at a newer schema or downgrade by deleting version rows. Progress recorded
   after the backup is absent from rollback; retain the failed candidate data for
   a separately reviewed reconciliation rather than merging it automatically.

The standalone UDP server does not currently own these optional SQLite services.
Its configuration/registry files must be preserved separately, and this storage
rehearsal does not migrate them. Runtime Xbox/server-profile switching remains
unfinished; this procedure does not enable it.

## Current-service recovery verification

```sh
python3 -m unittest tests.test_recovery_services -v
```

This additional integration check starts the actual canonical profile/economy
HTTP handler on temporary loopback ports, using fresh synthetic identities and
storage only. It never discovers an installed room configuration or opens player
data. It exercises both currently versioned storage and the previously shipped
unversioned schema through the same backup/migration/rollback tool.

On both candidate and rollback databases, the running service returns the saved
profile and revision, rejects a stale profile write, preserves catalogue/balance/
garage/pending rewards, and returns the original purchase/reward receipt on retry
without changing the balance or adding another car. Reusing a receipt identifier
with changed content remains a conflict. Candidate writes survive a service
restart, while rollback correctly returns to the pre-upgrade snapshot and excludes
post-backup progress. Ledger-only mode still refuses opaque profile replacement
and arbitrary economy uploads after restoration. The original synthetic source
and backup remain logically unchanged throughout.

This proves current application behavior on restored synthetic storage. It does
not prove that a previously released binary can read a newer schema, nor that an
owner's deployment, credentials, service manager or native game has passed an
upgrade. The operator rehearsal's `report.json` continues to describe storage
verification only; it does not claim these HTTP checks ran against its supplied
database. No smoke writes are automatically made to owner-selected databases.

## Keep service configuration explicit

| Configuration | Current boundary |
| --- | --- |
| Gameplay `server.private.ini` | UDP admission/world policy; `storage.state_directory` holds world-state output, not profile/economy SQLite storage. |
| Owner controller secrets | Gameplay player keys; preserve privately outside database backups. |
| Optional profile/economy service | Explicit `--config`, `--db`, `--bind` and `--port` arguments; its legacy private room/capability identity is separate from protocol-2 gameplay admission. |
| Ledger-only mode | Explicit `--authoritative-economy`; disables incompatible opaque snapshot profile operations and does not enable native economy integration. |

The gameplay INI does not accept optional HTTP-service settings or start that
service. Keep its private room/capability configuration and database path with
the preserved application release, and stop that service's writers separately
for a recovery point. Do not replace persistent profile/economy identities with
the gameplay server's random inner room or assigned player slots. Unified native
profile/service integration requires the still-unverified lifecycle APIs and a
stable authenticated identity mapping; a backup/recovery test does not supply
those missing contracts.

## Verify the tool without player data

```sh
python3 -m unittest tests.test_upgrade_rehearsal tests.test_recovery_services -v
```

The fixtures use temporary databases only: legacy profiles/economy and duplicate
custom rows, committed WAL data, future/malformed schemas, injected mid-migration
failure, unexpected row mutation, immutable previous evidence, and CLI privacy.

Next action (under 2 minutes): read `report.json` and check its three pass fields;
do not cut over based on an absent, refused or incomplete report.
