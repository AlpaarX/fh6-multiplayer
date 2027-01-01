# Native player markers — 2026-11-03

The local desktop shortcut’s **Start game** loads directly into free roam after a short loading spinner, without requiring Start/Continue or opening the house menu. Starting directly from Steam keeps the normal intros and menus.

Combined signed build **4b5c0108fd3d** includes the graphics UI smooth-name/flicker
fix and native minimap/full-map markers. Disconnect with the games unpaused,
Check updates on both launchers, then reconnect. The markers follow the rendered
remote car and detach on disconnect. Native lifecycle/captured-code/relocated
Windows module fixtures passed; the user confirmed markers work on both PCs.
See [native marker implementation and validation](native-map.md).

# Graphics-frame social UI — 2026-11-03

Chat, projected remote-car names/IDs, and the backtick players list now render
in the DirectX 12 backbuffer. Y/Enter/Escape and the existing input suppression,
player IDs/names/pings, pause hiding, and transport remain in use. The helper
owns only a message-only timer window, not layered/topmost desktop windows.

See [graphics renderer validation and limitations](frame-ui.md). After the
signed update, disconnect, Check updates, and reconnect on each PC. A live
Linux graphics-only probe passed; complete multiplayer UI on both PCs still
requires user confirmation.

# Pause and social UI — 2026-11-03

Set **Settings → HUD and Gameplay → Pause on Focus Lost → Off** on each PC.
The user confirmed Alt+Tab keeps simulation running with this setting. No game patch is needed.
The launcher relay and helper networking continue during manual pause. New native car creation waits for resume; paused time does not exhaust the load timeout. Native cleanup still needs engine updates: resume before disconnect cleanup can finish.

Local live integration verified on 2026-11-03: simulated host joins while paused, resume creates the proxy and acknowledges queued placement, disconnect while paused retains resources, resume completes cleanup, and the game survives 60 seconds. Independent original-hook/no-extra-car checks passed. Join target was the original parked position; an in-flight load pause was not tested. [Evidence](../recordings/manual-pause-live-20261103-123704/audit-summary.json).

Enter **Player name** before hosting/connecting. Names are saved outside immutable release directories and sent to the other peer. Current capacity remains two players: host ID1, guest ID2. Chat shows name and ID, in bold outlined text at the top right with transparent background and colored server/connection notices. The idle control legend is removed. Y opens input, Enter sends, Escape cancels. Hold backtick (`) to view IDs, names and server round-trip pings. Unknown ping displays `--`; remote ping is the other player's reported server RTT. Chat/player list hide while the native pause flag is set and while the game is unfocused.

The pause reader follows the game's IsGamePaused evaluator (RVA471f0a0): app global A82A8C0 → manager1D0 → byte38, with getter/flag-reader code fingerprints and simulation identity checks. Captured read-only transitions and UI preview: diagnostics/social/. No pause guesses based on keyboard events.

Host `/setspawn` saves the parked car's position and heading in the persistent launcher INI. It affects future player connections only. The joining player queues placement while paused/loading, then the existing PostPhysicsUpdate callback invokes the validated native placement wrapper once. Host-only pose packets bind to the joining stream, repeat until placement is acknowledged, and reject guest-authored offers and invalid coordinates/bases. Duplicate delivery does not teleport twice. Native placement verifies retained simulation membership, current owner/physics/info/generation and refuses the remote proxy. Spawn persistence and protocol/native fixtures passed; live two-PC spawn confirmation remains pending.

Above-car name/ID labels use a separate transparent click-through window. The reader validates the simulation -> first environment -> native camera interfaces, then projects the rendered proxy's physics position plus2.2m using the native view and far-frustum corners. Labels cull behind the camera, offscreen, beyond250m, during pause/focus loss, and after250ms without fresh samples. Projection tests cover the captured native camera and asymmetric frustums. Native map/minimap markers remain in progress. Tire sound issues are deferred in TASKS.md.

---

Latest motion update: see [smoothing.md](smoothing.md) (buffered pose playback;
network session cap removed). Older verification notes below are historical.

# Simple desktop launcher — 2026-11-01

Linux entry: desktop/application-menu **Forza Multiplayer**.
Source shortcut: `ForzaMultiplayer.desktop`; Linux wrapper: `run_launcher.py`.
Windows package: `build/forza-multiplayer-windows.zip`; extract all files and
open **ForzaMultiplayer.exe**. No Python, compiler, CMD or PowerShell needed
on Windows. Existing server address and room key are preset for this home LAN.

## Normal use

1. Open the launcher. On Windows, Choose the installed game executable or
   shortcut once; its path is saved. Linux Start game uses the existing Steam
   shortcut and Proton prefix without changing either.
2. Start game, enter Horizon Solo free roam and park. Optional Check game
   performs the existing read-only executable/native-entry/player checks.
3. Host server on one PC; Connect on the other. Hosting also connects the host
   as peer1. Joining uses peer2. The host address is displayed in the address
   field; Room key is an advanced, masked setting shared by both players.
4. Disconnect requests native removal and waits for the normal60second final
   stability check. Closing the window also requests removal and keeps the
   launcher alive until the helper exits. F7 in game remains available.

Start/Connect/Host are disabled while a helper owns the session. Logs remain
available through Open logs. Friendly errors cover a moving car, game not ready
and an existing spawn helper. Waiting for a peer continues until you cancel, and active network sessions
have no fixed duration cap. Disconnect and peer-loss cleanup remain enabled. The current helper adds buffered motion and uses the engine callback route
without periodic maintenance pauses. See module-route.md for local validation.
The helper also selects the remote player's model automatically with a stock
setup; see remote-models.md. Animation and automatic rejoin remain unchanged.

## Implementation and process ownership

`launcher.c` is a small Win32 GUI cross-compiled with the existing Clang/Wine
SDK. It runs natively on Windows and under the existing Proton prefix on Linux.
`launcher_relay.h` implements the existing112byte two-peer UDP protocol using
nonblocking sockets, polled from the GUI timer. It preserves room validation,
finite/proper-basis validation, capacity2, no self echo, replay/live identity
checks, cached initial pose, LEAVE, and3second expiry. Native and Python relays
are wire-compatible. No Python server or terminal is required when using Host.
No firewall, router, save or game graphics settings are modified.

`pose_wire.h` contains the shared packed datagram and transform validation.
`pose_network.h` now reuses it without changing the wire format. The native
helper accepts an optional per-launch named event through FH6MP_STOP_EVENT.
The GUI sets this event for Disconnect/Close. The helper maps it onto its
existing stop_requested path while waiting or driving a proxy. It never changes
native lifecycle ownership or forcibly terminates a helper process.

The GUI reads structured helper output from per-session files, with no console
windows. It monitors process completion before enabling another connection.
When hosting, the relay remains alive through native cleanup, then closes.
The Linux wrapper runs in a transient systemd user service fh6-launcher. A GUI
crash doesn't let the wrapper finish its service while its fh6-client.exe owner
remains: it waits for the existing bounded native cleanup path. Windows child
processes also aren't explicitly terminated when the GUI closes/crashes.

Immutable runtime images live in build/launcher-runs/<combined-GUI-helper-hash>.
Linux preferences/logs live in launcher-state/ and survive rebuilds; fixtures
use separate launcher-state-fixture/. Windows saves launcher.ini and logs/
beside the extracted executable. run_launcher.py accepts developer-only
--prefix/--proton overrides; the desktop shortcut needs no arguments.

## Verification

- All16Python protocol/transfer/capture/decoder tests passed.
- Native spawn/airbreak/lifecycle fixture passed, including a new launcher stop
  event test and existing aligned remote-pose/cancel/unload tests.
- Native launcher self-test passed real UDP join/cache/two-way delivery,
  no-self-echo, replay/takeover/capacity rejection, LEAVE/rejoin/timeout, proper
  basis validation and separate-process graceful stop-event signaling.
- Window-scoped desktop verification under Proton confirmed Connect -> Connected,
  Disconnect -> Disconnected safely, and closing an active fixture session
  waiting for cleanup before the window/process exited. These are fake helper
  sessions with no game injection; their short cleanup delay is a fixture only.
- Actual game preflight through the GUI correctly refused a moving car at
  1.078m/s, native_checks=1, with no game writes. This prompted the friendly
  Park your car first message, also covered by the final native self-test.
- Final ZIP download was checked byte-for-byte against built GUI/helper images.

The native Windows GUI has not yet been exercised on the second PC. The
preceding command-line backend did pass a real Linux+Windows two-PC movement
and cleanup trial. The new GUI stop event passed isolated lifecycle tests; a
fresh live two-PC session via these buttons remains the next user check.

Build: `make -C . launcher`, then
`python3 tools/build_launcher_package.py`.
Native isolated self-test: run build/ForzaMultiplayer.exe --self-test using the
existing /tmp/fh6-native-probe-tests prefix. Report: build/launcher-self-test.log.


## Linux shortcut reopen FIXED — 2026-11-01

User couldn't reopen Linux launcher after game restart. A stale Proton
start.exe/conhost kept fh6-launcher.service active while no GUI or native
helper existed; run_launcher.py returned silently on is-active. Confirmed no
GUI/helper before replacing ONLY stale launcher scope; current game remained
running (PID481580). Native image/window and helper lifetime are now tracked
separately from the Proton stub. Closing GUI exits its wrapper once native
owners are gone, even if the stub lingers. Native helper ownership is always
checked before stale-scope recovery, with20s startup grace.

An already-open shortcut now writes show-launcher.request; the running wrapper
invokes the GUI's --activate path to restore/focus its existing window, with
no duplicate dialog. Duplicate native instances also restore the first window.
Matching runtime-image path/case/separator and service ownership safety tests
pass. Actual desktop shortcut restored a foreground existing window (X11 active
window matched launcher), then close/reopen test passed: service released on
close and gio launch recreated GUI. No game/helper/car shutdown was needed.
Windows package rebuilt for new activation behavior; existing Windows install
doesn't need updating for this Linux wrapper fix. Source/shortcut paths remain
unchanged. Final launcher left open idle for user.

## Linux Steam launch handoff — 2026-11-02

The GUI and game helper share Forza's Proton prefix. Steam's
`waitforexitandrun` waits for existing prefix processes, so an idle GUI could
previously block game startup. The Linux wrapper now temporarily closes the idle
GUI when Start game is requested or a queued Steam launch is detected, waits up
to120seconds for the game process, then reopens the launcher. It never yields
with an active child, never kills a helper/wineserver, and protects the pending
handoff against another shortcut activation. This changes no Steam launch
options, saves, game graphics settings or prefix contents.
