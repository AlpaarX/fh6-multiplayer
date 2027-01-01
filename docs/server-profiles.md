# Separate server progress

Required behavior: normal startup loads the existing Xbox profile; joining a
server loads that server's separate profile; disconnect saves server progress
and restores the Xbox profile. **That session transition is not implemented.**
The startup provider below is an experimental integration tool, not the requested
join/disconnect feature. See the [runtime transition contract and native capability
gates](session-profile-transition.md) before implementing session switching. Local startup has been returned to Xbox mode. The
installer now defaults to Xbox mode; `--mode server` is an explicit experiment.

Status: installed locally for testing; isolated Windows save-provider tests pass.
Fresh-profile startup, gameplay save and reload still need live confirmation.
Initial live startup exposed the
PC game's requested-root check (`E:0-19-L-8`). The provider now selects the game's
existing provider-managed-root branch on its save-storage instance. This uses a
private instance vtable copy, preserving all other methods and the original
table. The supported executable's PE identity, exact initialize call site,
caller context, requested-root string and table bounds are checked before the
instance changes. No game instruction, global vtable or original save directory
is replaced. The game assigns its returned private root through its own code.
The native fixture verifies table/method preservation and independent instance
behavior; startup with this route still requires live confirmation.

Folder-size and quota calls use directory metadata and do not open or read save
file contents. They continue to work while the game holds a writer exclusively;
uploads still refuse locked/inconsistent files. The snapshot backend has no
eligible rollback history. Recovery add-user options fall back to syncing the
latest snapshot, without claiming a historical version was restored, as described
in [the SDK's rollback fallback behavior](https://learn.microsoft.com/en-us/xbox/playfab/player-progression/game-saves/rollback).

Server mode uses a fresh native game save, stored as a complete snapshot in a
SQLite database on the private host. Credits, experience, owned cars, upgrades,
and other fields serialized by the game stay together. The database stores opaque
native save files, rather than editable SQL columns for individual economy values.
This legacy provider supplies save isolation and persistence, not an authoritative
economy. The new [server economy ledger](server-economy.md) has separate typed
credits, XP, car ownership, host-issued rewards and server-priced purchases.
It does not yet drive the native game. Legacy snapshot uploads still cannot
distinguish ordinary gameplay from a trainer-modified balance. Strict ledger mode
refuses this provider's downloads/uploads until a native economy adapter exists;
do not activate that mode for gameplay yet. Rejecting UDP guest commands alone
does not prevent modified native save uploads.
It does not copy or edit the Xbox save. Xbox sign-in still provides game access;
this component replaces save storage, not Xbox authentication or achievement APIs.

Each installation generates its own random player capability. Server identity
comes from the room and that capability, not an Xbox ID, player name, or temporary
multiplayer slot. Keep `fh6-server-profile.ini` private and backed up: its token
is how this installation returns to the same server progress. Do not distribute
one configured INI to both players. The installer generates a different token
on each PC. Changing the room gives that player a different fresh profile.

## Host database

Run on the configured LAN host, from `multiplayer/`:

```sh
python3 tools/profile_server.py --bind 0.0.0.0
```

The default database is `launcher-state/profiles.sqlite3`, TCP port 20068. The
service reads the existing `lan-room.json`; its key and each player's capability
are required for requests. No Xbox credentials are sent to this service.
Back up the SQLite database using SQLite's backup API while running, or copy it
after stopping the service. The database persists when the relay or launcher exits.

The database service is separate from the UDP vehicle relay. Start it before
loading a server profile. The separate Forza Trainer application can run without the UDP server.
Ordinary Xbox-profile Solo trainer use also needs no profile database service.

## Experimental startup provider only

This procedure does not implement server join/disconnect switching. Normal player
startup must remain Xbox mode; do not run a server-mode experiment to satisfy the
required runtime transition. The installer defaults to Xbox mode. Server mode
requires an explicit `--mode server` in a separately authorized isolated test.

1. Close the game normally. Build with `make launcher profile-proxy`.
2. Preview with `python3 tools/configure_server_profile.py`.
3. After approving the replacement, install with
   `python3 tools/configure_server_profile.py --apply`.
4. Start the game normally in Xbox mode. Only a separately authorized explicit
   server-mode experiment starts with an empty server profile; this is not a
   session profile switch.

The installer preserves the exact original library as
`game/PlayFabGameSave_xbox.dll`, installs the startup adapter as
`game/PlayFabGameSave.dll`, and writes `game/fh6-server-profile.ini`.
The default Linux/Proton cache is inside the game's C: drive under
`users/steamuser/AppData/Local/FH6PrivateProfiles`. It is separate from the Xbox
PlayFab folders. Each download uses a new run directory; previous files survive.
Setup refuses to change providers while a game is running, replace an unknown
DLL, or overwrite an unrecognized original backup.

Return to the original Xbox save by closing the game and running:

```sh
python3 tools/configure_server_profile.py --mode xbox --apply
```

This preserves the server identity and database progress. Mode is fixed for the
game process lifetime. Switching profiles requires a full game restart; Host,
Connect and Disconnect never swap a loaded profile.

On Windows, extract `fh6-server-profiles.zip`, install Python 3, then run from its
folder, substituting the installed game directory and launcher's settings path:

```powershell
python tools/configure_server_profile.py --game-dir "D:\Games\Forza\game" --launcher-config "D:\ForzaMultiplayer\launcher.ini"
python tools/configure_server_profile.py --game-dir "D:\Games\Forza\game" --launcher-config "D:\ForzaMultiplayer\launcher.ini" --apply
```

The Windows commands above also default to Xbox mode. The optional provider
package does not contain an original game DLL, Xbox saves,
or a player capability. The room settings match the existing private launcher.
Normal launcher updates retain the existing two-executable update format; this
startup provider has a separate one-time installation.

## Save behavior and boundaries

The adapter exports the supported library's complete 40-export ABI. Xbox mode
forwards arguments unchanged to the preserved original. Server mode handles
initialization, add-user, folder, quota, description, upload, and shutdown itself;
it never calls the original PlayFab save initialization/download/upload/reset APIs.
The exact original DLL hash is required for the three private GRTS XAsync bridges
used to complete the game's asynchronous calls. Unknown builds are refused.
Callbacks run through the real runtime's task queue; input callbacks do no I/O.

The game reads and writes its normal native files under the private run folder.
Its upload calls commit snapshots to the database with a revision check. A fresh
identity gets an empty snapshot, never an imported Xbox save. A stopped database,
bad configuration, stale revision, or unsupported provider fails the operation;
server mode never falls back to Xbox storage.

Failed uploads leave a durable pending marker and the local save files. The next
startup retries that upload before downloading a profile. A stale revision is
refused, preserving both the pending local files and the newer database save for
manual resolution. If an upload committed but its response was lost, this same
conservative conflict refusal applies. Do not delete the cache to bypass it.

The helper checks a loaded server profile's room before joining. An unreadable
provider mapping is refused, rather than mistaken for an absent Xbox provider;
malformed or truncated profile-requirement flags are also refused. This check is
not server authentication or proof of a runtime profile transition. Explicit
server-mode installation also sets `server_profiles=1` in the local launcher settings, which makes Host
and Connect refuse a game with no loaded server profile. Restoring Xbox mode
clears that requirement. Legacy installations without this setting continue to
use their existing account profile. This is migration compatibility, not account
isolation; each PC needs the optional provider installed to use database saves.

## Verification

```sh
make profile-fixture
FH6_RUN_PROFILE_TESTS=1 python3 -m unittest discover -s tests -p test_profile_proxy.py -v
```

The native test uses `/tmp/fh6-profile-tests`, temporary copied libraries, fake
save content, and a temporary HTTP/SQLite server. It never opens or attaches to
the game. It exercises fresh download, save/reload across two processes, failed
upload retention/recovery after another restart, real GRTS completion callbacks,
and ten-argument forwarding in Xbox mode. C sanitizer checks reject truncated
snapshots, traversal, Windows device/alternate-stream paths, and case aliases.
Server tests cover persistent identity, room/player separation, authentication,
atomic revision conflicts, and malformed snapshot refusal.

For live verification after activation, confirm fresh progress, make one normal
gameplay save, close normally, reopen, and confirm server progress returns.
Then switch to Xbox mode and confirm the original garage/balance is unchanged.
Logs are `game/fh6-profile.log`; they omit tokens and room keys.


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
