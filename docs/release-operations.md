# Release and operations

Updated 2026-11-04. These tools build review artifacts and perform offline checks;
they do not publish, deploy, change a running server, or launch the game.

## Local checks and CI

Run from the multiplayer source root:

```sh
python3 -m release.check source
python3 -m release.check native
```

`source` needs Python 3.10+, a host C compiler (`cc`), Clang, OpenSSL, `ld.lld`,
and LLVM utilities (`llvm-nm`, `llvm-readobj`, `llvm-objcopy`). The staged diagnostic
fixture builds and relocates a native module without running the game. The runner
checks these prerequisites before discovery. It runs
canonical unittest discovery with compiled protocol fixtures and isolated UDP/HTTP
subprocess tests. Signing regression tests use a generated temporary identity;
the real publisher key and `prepare_update_key.py` are never used by this runner.
The opt-in Proton save-provider and Windows updater checks are explicitly disabled.

`native` needs GNU Make, Clang, `ld.lld`, `lld-link`, and Wine development headers
and import archives. The current Makefile expects headers at
`/usr/include/wine/{windows,msvcrt}` and archives at
`/usr/lib/wine/x86_64-windows/`. It cross-compiles `build/fh6-client.exe` and the
launcher UI, then runs native map/world/loading/trainer host fixtures. It does
not build the updater starter, because that target prepares a publisher identity.
No Windows executables or game processes are run.

A container recipe provides the same command:

```sh
docker build -f release/Containerfile -t fh6-native-check .
docker run --rm fh6-native-check
```

The container pins an official base digest, official package snapshot, repository
database hashes, and exact installed package inventory. Clean source/native checks
have run successfully; see [release readiness](release-readiness.md) for exact
versions, retained evidence and results. `.dockerignore` excludes private runtime
state, keys, captures and generated binaries. CI uses this same container; remote
GitHub execution remains unobserved. Binary hashes are recorded per build; this
is not a claim of identical output across arbitrary host toolchains.

## Standalone server review releases

```sh
python3 -m release.server_release --version 0.1.0-preview.1
```

This creates `build/server-releases/fh6-server-0.1.0-preview.1.zip` and a SHA-256
sidecar. Only files from `server.package.FILES` enter the archive. File symlinks
are rejected. Fixed ZIP timestamps and sorted members make repeated packaging of
the same source/version deterministic within the same compression toolchain.
Reusing a version with different artifact bytes is refused, preserving the old
artifact. Output creation does not read the room key or any configured database.

`release.json` records version, supported configuration/protocol schemas 1 and 2,
Python >=3.10, two-player capacity, legacy/authenticated modes, automatic
authorization renewal, and hashes/sizes of every server file. The archive is explicitly **unsigned**. Its hash detects corruption when
compared with a separately trusted value; it does not authenticate a publisher.
Server signing and Internet acceptance remain unfinished. Authenticated protocol-2
admission/control now has isolated tests; that does not certify the combined
native client or public hosting.
See [the server guide](../server/README.md) for its actual supported behavior.

## Client artifact selection

The existing client publisher now selects `build/fh6-client.exe`, the production
helper built by `make client`, instead of `build/spawn_once.exe`, the research
helper. Signed manifest names and immutable release layout are unchanged.

The Linux launcher still prioritizes a verified published launcher/helper pair.
It can now use that pair without local build files. When no published pair exists,
it prefers the production helper; the old research helper remains a compatibility
fallback for older installations and explicit fixture runs.

`tools/build_launcher_package.py` is the existing **private LAN publishing**
entry point. It signs and updates a local feed and seeds the private room/update
endpoint into its bundle; do not run it to produce a public generic download.
The reviewed artifact gate is implemented; signed generic delivery remains
unfinished. The credential-free preview below is a local review artifact. No new signed client release was
published by this implementation pass.

## Generic credential-free client preview

```sh
make client build/launcher-ui.exe
python3 -m release.client_release --version 0.1.0-preview.1 \
  --launcher build/launcher-ui.exe --client build/fh6-client.exe
```

The output is `build/client-releases/fh6-client-0.1.0-preview.1.zip` with a SHA-256
sidecar. Its allowlist contains the fixture-free launcher renamed
`ForzaMultiplayer.exe`, the production `fh6-client.exe`, generic `launcher.ini`,
README, MinHook license notice, and `release.json`. Ordinary nonempty bounded
input files are required; file symlinks are rejected. Sorted members and fixed
ZIP timestamps make repeated packaging of the same inputs deterministic within
the same compression toolchain. A reused version cannot replace different bytes.

Default settings point to `127.0.0.1:20067`, use `client_mode=legacy`, and leave the
room/game fields blank. No installed INI, update feed, signing key, private room,
player identity, credentials, server, or runtime data is read or bundled. The
server owner supplies address/port and access material separately. Authenticated
mode is selected in the launcher and uses an owner-provisioned private
`server-auth.ini` beside `launcher.ini`, or an absolute `auth_file` setting; the
private file is never part of the review artifact. Legacy remote players must
select different slots; authenticated sessions receive their slot from the server.

The manifest records supported protocols 1/2, capacity 2, default legacy mode,
each file's size/hash, `signed=false`, and disabled automatic updates. There is
no updater starter/key/feed in this layout. Check updates explains that a new
reviewed ZIP must be obtained manually. The launcher Host button remains the
legacy LAN flow. Local server controls manage the separately installed standalone
server; Linux uses the installed project bridge. See [local hosting](local-hosting.md).

This is an **unsigned preview**, not a signed installer or a published release.
Use it to inspect and test the combined binaries locally. No two-PC or Internet
acceptance is established by building the ZIP; normal Xbox startup is preserved
and runtime server-profile switching remains unfinished.

## SQLite backup and restore

The profile/economy database can contain committed transactions in a WAL sidecar.
Use SQLite's backup API instead of copying just the main database while running:

```sh
python3 -m release.sqlite_backup backup /path/profiles.sqlite3 /path/backups/profiles-20261104.sqlite3
```

The source opens read-only; the API copies a consistent committed view, including
WAL data. Both source and copy receive integrity checks. The destination must be
new, with no database or sidecars already present, and is created with owner-only
permissions. Existing destinations are never overwritten. Protect backup files
as private server/player data; keys and configuration need their own protected
backup and do not enter the database copy automatically.

Restore while the profile service is stopped, into a new path:

```sh
python3 -m release.sqlite_backup restore /path/backups/profiles-20261104.sqlite3 /path/restored/profiles.sqlite3
```

Start the service using the restored path only after reviewing the copy and the
configuration. The tool deliberately does not replace the old file or reconfigure
or restart any service. Restore testing in this pass used only temporary fixture
databases; no active database was opened by the implementation checks.

Canonical profile/economy services now apply transactional, numbered component
migrations and refuse unsupported schemas before changing them. Existing rows
and receipts are preserved. Deployment recovery still requires a reviewed backup
and an isolated upgrade/rollback rehearsal; a migration test alone does not
establish application-version rollback compatibility. The dedicated relay's
`world-state.json` is separate desired-state output, not profile/economy storage.

## Isolated upgrade rehearsal and diagnostic export

Use [the storage upgrade guide](server-upgrades.md) to rehearse migration and
restoration into a new private directory. It compares existing rows and restores
the original backup without deploying or replacing databases. Older application
compatibility and post-backup progress remain explicit rollback limitations.

Standalone server downloads also include
`python3 -m server.diagnostics --log /path/server.log --output /path/new-report.json`.
The [diagnostic exporter](server-diagnostics.md) summarizes allowlisted events and
fixed repair instructions, omitting paths, addresses, credentials and raw lines.
It reports supplied log snapshots, not current live health or game acceptance.

## Validation matrix

| Layer | Evidence in this implementation pass |
| --- | --- |
| Server artifact/config tooling | Deterministic ZIP, allowlist, hashes, immutable version, and symlink rejection tests pass. |
| Backup/recovery | Isolated WAL backup, new-path restore, integrity, permissions, and overwrite refusal tests pass. |
| Client artifact/selection | Generic credential-free allowlist, hashes, deterministic immutable ZIP, input rejection, production preference, fixture fallback, published priority and published-only operation tests pass. |
| CI/container | Pinned container source/native/artifact checks pass; remote workflow execution pending. |
| Game, GPU, two-PC, Internet | Not exercised by these tools. Existing confirmations do not certify the new combined build. |


## Authorization renewal previews

Client/server manifests now advertise `authorization_renewal: true`. Update both
endpoints for renewal support; existing protocol-2 builds without it still expire
at their initial authorization deadline. The matching `0.1.0-preview.4` local
artifacts include automatic renewal, retry/idempotency protection, and unchanged
idle/revocation cleanup. They remain unsigned review packages, not a publication
or live gameplay certification.
