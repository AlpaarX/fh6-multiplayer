# LAN launcher updates

Windows users install the new starter ZIP once, extracting to a writable folder.
Keep the entire `releases` folder beside `ForzaMultiplayer.exe`. Double-click that
same root executable for every launch. It checks the Linux host automatically,
installs a signed release when available, then opens the launcher. The launcher
also offers **Check updates** while disconnected. The game can remain open.

The one-time move to a new folder requires choosing the installed game once.
Existing installations can preserve that path by copying only the `game=` line
from the old `launcher.ini` to the new one. Keep the new `update_url` setting.
Subsequent updates retain the root settings and logs automatically.

## Publisher workflow

1. Run `make -C . launcher`.
2. Run `python3 tools/build_launcher_package.py`.
3. Reopen the Linux launcher to use its new local build. Windows clients pick up
   the published release on their next open or through **Check updates**.

The package builder publishes immutable, content-addressed releases in
`build/launcher-updates/releases`. It signs the manifest with the persistent
RSA-2048 publisher identity in `update-signing-key.pem` (mode 0600). Never
package or share this private key. Preserve it in backups: installed starters
pin its public key and reject releases signed with a different identity.
`prepare_update_key.py` refuses to silently replace an established identity.

The persistent user service `fh6-launcher-download.service` serves the starter
ZIP and a narrow allowlist of update files on the existing LAN TCP8765 endpoint.
Its capability path is stored in `launcher-update-host.json`. It starts with the
Linux user session; it has no four-hour expiry. No firewall rules were changed.
The update URL currently uses host address 192.168.0.135. If that address changes,
client `update_url` settings need the new address. A router DHCP reservation can
keep the address stable.

## Installation behavior

The stable starter downloads a bounded INI manifest and detached signature,
verifies RSA PKCS#1 SHA-256 against its pinned publisher key, downloads only the
two fixed executable names, and checks their exact lengths and SHA-256 hashes.
Both binaries and signed metadata must validate before selecting the release.
Interrupted or rejected updates keep the previous installed release selected.
Host unavailability falls back to the installed release, whose signature and
binary hashes are checked again before execution. A corrupt local release is
refused. Downloads never write game files or overwrite running executable files.

The launcher UI and helper are installed together in each release directory.
Settings/logs live outside release directories. Updates never terminate a game
or helper. **Check updates** is disabled while a child session or preflight is
active, and its handler independently checks that condition. Reopening the
starter during an existing launcher session activates its window instead of
updating. Older release directories are retained for recovery.

The starter itself is stable infrastructure; this first update format updates
its UI and helper, not the starter executable. Linux uses the latest published launcher/helper pair through `run_launcher.py`
and immutable `launcher-runs` directories. It checks the manifest hashes and
content-addressed version before staging; unpublished local builds do not replace
the published pair. With no published feed, development builds remain available.
Its Check updates button requests a safe reload while disconnected. It does not download
the Windows package. Both PCs must update to receive wheel and engine packets.

## Validation

`python3 -m unittest discover -s multiplayer -p 'test_*.py'`

`FH6_RUN_UPDATER_TESTS=1 python3 -m unittest discover -s multiplayer -p test_launcher_updates.py -v`

The second command executes the compiled Windows starter in an isolated Proton
prefix at `/tmp/fh6-launcher-updater-tests`. It verifies a signed upgrade, retained
settings and previous release, truncated transfer rejection, same-length altered
binary rejection, bad signature rejection, offline fallback, and corrupt local
release refusal. It never launches the fixture payload or attaches to the game.
Native Windows starter display and first launch remain a user validation step.
