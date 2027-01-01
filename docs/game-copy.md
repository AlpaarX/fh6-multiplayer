# Resumable game-folder copy to Windows

Prepared 2026-10-31. User confirmed the Windows ZIP downloaded after allowing
TCP8765 from the home LAN on Ethernet. No further firewall changes were made.

`serve_game_copy.py` serves the installed `game/` folder read-only using an
index manifest and byte ranges. No 159GiB intermediate archive is created.
It excludes the two mutable vkd3d cache files, symlinks and files outside game/.
The current inventory contains16367files,170429068466bytes (158.72GiB).
Saves/Proton prefix, account sessions, and multiplayer diagnostics aren't copied.
This copies files only and does not grant another game entitlement.

The managed service `fh6-game-copy` is listening on192.168.0.135:8765 for up to
8hours. It replaced the previous ZIP-only download service (which is stopped).
Read the current helper URL with:
`journalctl --user -u fh6-game-copy -n10 --no-pager -o cat`.
The token is persisted in recordings/game-copy-token.txt (mode0600), so the
same Windows helper can resume after a server restart. Don't post it publicly.

Windows action: download copy-game.zip from the supplied URL, extract, run
START-COPY.cmd, and enter a new local drive folder with180GBfree, for example
D:\Games\Forza Horizon 6. No admin rights or Python required. Keep Linux host
awake and leave receiver open. Estimate25–40minutes on1GbpsEthernet;100Mbps
links require roughly4hours. Actual copy speed has not yet been measured.

copy_game.ps1 downloads each file with Windows curl.exe byte-range continuation.
Completed indices are appended to a state file; an interrupted file remains in
.fh6-lan-copy/ and resumes on the next run with the same destination. Existing
untracked destination files are reused only after matching source SHA256;
conflicting files are refused, not overwritten. It checks available drive
space and verifies the supported game EXE SHA256 when complete. It does not
compute every source-file hash on the normal first copy. A source size/mtime
change returns409 and requires a refreshed manifest. Avoid updating the source
game while copying. The Windows PowerShell receiver itself is not yet executed
on a real Windows PC; ask for the exact console error if it fails.

Validation passed: manifest, complete file, byte range206 and Content-Range,
invalid ranges416, wrong token/path traversal404, changed source409, Windows
case/path compatibility and live server/helper ZIP/executable byte-range checks.
Stop the read-only server after a confirmed complete copy with:
`systemctl --user stop fh6-game-copy`.
