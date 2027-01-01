#!/usr/bin/env python3
"""Package the native launcher and helper; no game data or account state."""
import hashlib
import json
from pathlib import Path
import zipfile
import shutil
import secrets
from launcher_release import publish, atomic_write

ROOT=Path(__file__).resolve().parents[1]
room=json.loads((ROOT/'lan-room.json').read_text())
feed=ROOT/'build/launcher-updates'
version=publish(feed,(ROOT/'build/launcher-ui.exe').read_bytes(),(ROOT/'build/fh6-client.exe').read_bytes())
settings_path=ROOT/'launcher-update-host.json'
if not settings_path.exists():
    settings_path.write_text(json.dumps({'token':secrets.token_urlsafe(24)},indent=2)+'\n')
    settings_path.chmod(0o600)
token=json.loads(settings_path.read_text())['token']
update_url=f"http://{room['server']}:8765/{token}/updates"
folder=ROOT/'build/forza-multiplayer-windows'
# Stage from scratch so old flat executables never leak into the starter ZIP.
staging=ROOT/'build/forza-multiplayer-windows-staging'
if staging.exists(): shutil.rmtree(staging)
staging.mkdir()
(staging/'ForzaMultiplayer.exe').write_bytes((ROOT/'build/launcher-starter.exe').read_bytes())
release=staging/'releases'/version
shutil.copytree(feed/'releases'/version,release)
# Seed settings from the previous package to simplify the one-time migration.
(staging/'launcher.ini').write_text('[launcher]\nserver='+room['server']+'\nport='+str(room['port'])+'\nroom='+room['room']+'\ngame=\nupdate_url='+update_url+'\n')
(staging/'update-state.ini').write_text('[update]\ncurrent='+version+'\n')
if folder.exists(): shutil.rmtree(folder)
staging.rename(folder)
(folder/'README.txt').write_text('''FORZA MULTIPLAYER - SIMPLE LAN LAUNCHER

1. Extract this entire folder. Double-click ForzaMultiplayer.exe.
   It checks the Linux host for signed updates automatically on each launch.
   Check updates in the launcher also installs the latest release after you
   disconnect. Settings and logs survive updates; the previous release is kept.
   If the host is offline, the installed release opens without downloading.
   Keep the releases folder beside ForzaMultiplayer.exe.
   ONE-TIME MIGRATION: extract to a new folder. To retain the old game path,
   copy only the game= line from the old launcher.ini into this launcher.ini.
   Keep the new update_url line. Future updates require no ZIP downloads.
2. On Windows, use Choose once to select your installed game executable or
   shortcut. Start game opens it. Enter Horizon Solo free roam and park.
3. On the host PC, click Host server. On the second PC, click Connect.
   The server address and shared room key are preset for your current home LAN.
4. Disconnect ends the session safely. Closing the launcher also requests
   cleanup and a final one-second game check. F7 in game still works.
   Car removal requires game updates; resume the game if cleanup waits while paused.

The launcher saves the chosen game path and server settings. Open logs shows
session logs when troubleshooting. Room key lets you use a different private
room: both PCs must have matching keys. Host uses player slot 1; Connect uses
slot 2. Choose Host on exactly one PC. Windows needs no Python or terminal.

Current prototype: two players in Horizon Solo, with no fixed session time limit.
Forza Trainer is a separate application and download. This multiplayer launcher
has no trainer button and sessions do not start a trainer or provide its F6 menu.
Normal startup and Solo retain the Xbox profile. Runtime switching to a server
profile is not implemented; do not enable the experimental startup provider.
Remote cars now use the other player's actual model ID with a stock setup.
Paint, liveries, upgrades and tuning are not replicated in normal sessions;
the unfinished customization importer is disabled by default.
Set Player name before connecting; it is saved across updates. Chat shows names and IDs.
Chat: press Y to type, Enter to send, Escape to cancel.
Host AI control: /npcs off disables traffic and Drivatars; /npcs on restores
spawning; /npcs status reports progress. The host choice is saved and applies
to later joins. Disconnect restores AI locally. Both PCs need the new client.
Hold backtick (`) for the
player list with IDs/names/server RTT. Chat, name labels, and the players list
are drawn in the game graphics frame; no separate desktop overlay windows.
Chat hides during pause. Set Settings >
HUD and Gameplay > Pause on Focus Lost > Off to keep driving updates after Alt+Tab.
The host can type /setspawn while parked to save a position/heading for future
joining players. Queued placement waits for free roam when the joining game is paused.
Above-car name/ID labels follow the visible remote car. Native map/minimap
markers follow it and are removed on disconnect. Native fixtures passed;
two-PC marker visibility is user-confirmed; removal remains fixture-tested. While typing, keys
stay inside chat. Both PCs need this updated package for chat.
The client waits for the peer to return after disconnection and rebuilds the
extra car when the other player's model changes. Reconnect and car-change edge cases still need further two-PC testing.
Remote presentation: engine RPM, engine on/off, wheel rotation and steering
are now transmitted between peers. Both PCs must update to this release.
Remote road tire marks now use the other player's actual native wheel trails.
Test in the same loaded road area: take turns making a short skid, then check
that the other PC sees it. Object destruction is not synchronized in this build.
Sender-timed interpolation smooths position and rotation between network packets.
The receiver keeps its 100ms presentation buffer and predicts at most 50ms ahead
(up to 5 metres) to bridge short gaps, then holds. Both launchers should update:
Linux and Windows use Check updates after Disconnect.
The updated host relay accepts older clients but is required for timed packets.
The helper now applies poses through the engine update callback without periodic maintenance pauses.
The launcher and previous motion version passed real Linux+Windows sessions.
The remote-model update passed native fixtures and bounded Linux local tests
with a Ferrari F50 and a GR Yaris, including a remote model change. The user
subsequently confirmed different models work on both Linux and Windows PCs.
Chat passed a Linux local send/acknowledgement/echo and input-isolation check.
Two-PC messages and the revised Windows chat overlay are user-confirmed working.

Keep both game helpers alive until cleanup completes. Never force-kill a
helper owning a car. This app does not modify firewall/router settings or
transfer accounts/saves. It retains the exact supported game EXE check.
''')
(folder/'THIRD-PARTY-NOTICES.txt').write_text('MinHook v1.3.4\nhttps://github.com/TsudaKageyu/minhook\n\n'+(ROOT/'vendor/minhook/LICENSE.txt').read_text())
(folder/'SHA256.txt').write_text(''.join(hashlib.sha256(item.read_bytes()).hexdigest()+'  '+item.relative_to(folder).as_posix()+'\n' for item in sorted(folder.rglob('*.exe'))))
archive=ROOT/'build/forza-multiplayer-windows.zip'
with zipfile.ZipFile(archive.with_suffix('.zip.tmp'),'w',zipfile.ZIP_DEFLATED) as z:
    for item in sorted(folder.rglob('*')):
        if item.is_file():z.write(item,arcname=folder.name+'/'+item.relative_to(folder).as_posix())
archive.with_suffix('.zip.tmp').replace(archive)
print(f'Launcher package: {archive} ({archive.stat().st_size} bytes); private room key not printed')
