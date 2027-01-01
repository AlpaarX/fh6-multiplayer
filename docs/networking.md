# Peer engine audio — 2026-11-02

The updated helper and launcher transmit peer RPM/engine state and feed native per-model audio. See [peer-audio.md](peer-audio.md) for packet compatibility, lifecycle and validation. Native map/minimap markers remain pending; shared NPC traffic and destruction are deferred. Historical validation notes below retain their original context.

---

Latest update2026-11-01: [buffered smoothing](smoothing.md) passed Linux live
cleanup/stability checks, and the network session cap is removed. The new
[engine callback route](module-route.md) removes periodic maintenance windows
from network mode. Linux local cadence/lifecycle tests passed; Windows live
validation of the updated helper remains pending.

# Private two-peer pose prototype

Status: **one-PC network-to-car test passed, 2026-10-31 21:10 JST.**
The real game client sent its native player pose to a loopback UDP relay.
A separate simulated peer sent poses back through that relay. Those packets
created a second Silvia, moved it side to side, turned it, then removed it on
peer departure. The user confirmed movement and turning were visible.

Evidence: `recordings/network-test-20261031-120825-592841.log` and `.json`.
687 native pose applications; observed XYZ spans (1.405, 0.043, 2.651) metres;
observed yaw span 0.360 radians. Removal completed asynchronously, original
application code and callback were restored, allocation released, and the game
survived another 60 seconds. Read-only independent verification in
`recordings/network-test-cleanup-20261031.json` confirms the created car is
absent, the original player remains, and both hook sites/callback are original.

## Repeat the bounded one-PC test

1. Be parked in Horizon Solo free roam. Stop any spawn-hotkey helper with F7;
   allow its 60-second final stability watch to finish.
2. Run `python3 tools/run_network_test.py --background` from the game
   directory. The transient user service is `fh6-network-test`.
3. Watch the copy about 8 metres ahead move/turn for 30 seconds. The demo sends
   LEAVE, the native client removes the copy, and checks stability for 60 seconds.

F7 in the game requests native cleanup. Do not kill the service while a native
car/request is owned. No login autostart or firewall changes are installed.
Logs and machine-readable verification appear in `recordings/`.

## Components and wire format

- `pose_protocol.py`: exact 112-byte little-endian datagram, `<8s16sIIQQI3f12f`:
  magic FH6POSE1, room key, kind, peer ID, stream nonce, sequence, car ID, XYZ,
  and three padded native orientation rows. Padding is normalized to zero.
- `pose_relay.py`: two peers per shared room, no self echo, cached initial pose,
  sequence checks, live identity/address binding, LEAVE and 3-second expiry.
  Default listen address is loopback 127.0.0.1:20067. This is a private trusted-peer
  prototype with a bearer room key; it is not an encrypted public game service.
- `pose_network.h`: native Winsock host sends local poses at 20 Hz and receives
  only from its connected relay socket. Both ends reject non-finite/out-of-world
  positions and malformed/non-orthonormal/reflected bases. Duplicate/older
  sequence numbers are ignored within a stream. Missing peer updates for
  3 seconds trigger cleanup even if no LEAVE arrives.
- `spawn_command.c`: only the retained extra car receives native movement calls
  at RVA 0x2abd8d0 on the existing post-physics update thread. One aligned pose
  buffer uses a host/native pending/claimed/consumed handshake. Local player
  transform/controller is not written. Normal native unload owns cleanup.

## Current scope and remaining multiplayer work

The initial local test proved UDP delivery into a visible moving proxy.
A later Linux+Windows LAN test confirmed visibility and movement on both PCs
(see the evidence below). Internet play has not been verified. The native network mode handles one join/departure, then exits.

The proxy now selects the remote car ID through the engine catalog and
loads that model with a stock setup; see remote-models.md. Remote paint,
liveries, tuning and upgrades are not replicated. It is moved kinematically, including resetting its
velocity through the native placement wrapper, rather than simulating remote
controls. Wheel/steering animation, collision ownership, interpolation under
latency/loss, automatic rejoin, race/session state and
multiple remote cars are not implemented. The current engine callback route
has no periodic maintenance windows; the older application route retains them. Do not describe this as complete
multiplayer.

Native configuration for future manual client tests:
`FH6MP_ROOM` (32 lowercase hex digits), `FH6MP_RELAY_IP` (IPv4),
`FH6MP_RELAY_PORT` (1–65535), `FH6MP_PEER_ID` (nonzero, distinct per client).
Optional `FH6MP_ANCHOR` is a Windows path for a native local-pose JSON export.
Run `python3 tools/run_spawn.py --network` with that environment.
Start the relay with `python3 tools/pose_relay.py --room <key>`; use an
explicit `--bind` address only when preparing an authorized LAN test.

## Verification

`python3 -m unittest discover -s multiplayer -p 'test_*.py'`

`python3 tools/run_spawn.py --fixture`

The network tests include real loopback delivery, binary round-trip, invalid
room/size/magic/transform rejection, replay and identity takeover refusal,
capacity, cached join, LEAVE, expiry and rejoin. Native fixtures exercise
aligned pose consumption once on the extra car and cancellation that skips
movement and completes unload, alongside existing lifecycle checks.

## Home LAN and Windows peer — prepared 2026-10-31

Host address at preparation: **192.168.0.135**, Ethernet, UDP20067.
Windows peer package: `build/fh6-lan-windows.zip`. Contains the unchanged,
Proton-tested x64 PE helper, `01-check.cmd`, `02-connect.cmd`, README and SHA256.
Native Windows runtime behavior and second-PC LAN reachability are untested.
No Python/Proton/compiler is required on the Windows PC. The exact supported
game EXE hash still applies; a different game build is refused.

`lan-room.json` contains the matching private room key, host IPv4 and port.
This key is preset in the Windows connection script. Keep the ZIP within the
test group. No relay or client is started merely by preparing the bundle.
The local relay successfully bound the Ethernet address and forwarded between
two local UDP clients on that interface. This does not verify the remote PC's
route or the host firewall. No firewall or router settings were changed.

Sequence for the actual test:

1. On Windows, extract the ZIP, enter Horizon Solo parked, run `01-check.cmd`.
   Review `preflight.log`: require `SPAWN_PREFLIGHT=PASS no_game_writes=yes`.
   The helper only opens/reads/validates in this mode; it does not patch the game.
2. On this Linux host, enter Horizon Solo parked. Start relay:
   `python3 tools/lan_session.py server --background`.
   Start host client: `python3 tools/lan_session.py client --background`.
3. Within120seconds, on Windows run `02-connect.cmd`. Both players should park
   several metres apart in the same area before joining, to make each proxy
   visible at the other player's actual world coordinates. Same-position
   players would overlap their proxies. Each client currently copies its own
   car model, so choose the same car for the first test.
4. F7 in either game's focused window removes its proxy and stops its client;
   the other client removes its proxy on departure/timeout. Keep both helpers
   alive through cleanup and the60second stability watch. Retain network.log.

Services: `fh6-lan-relay` and `fh6-network-client`. Only after BOTH native
clients have finished cleanup, stop the relay if desired:
`systemctl --user stop fh6-lan-relay`. Do not stop the native client service
with systemctl while it owns a car/request; use F7 in the game instead.
The Linux client uses peer1; Windows uses peer2. No automatic rejoin yet.
If host IP changes, update lan-room.json and Windows02-connect.cmd together.


## Real two-PC visibility CONFIRMED — 2026-11-01 JST

User confirmed: "Visible on both PCs" (Linux host + native Windows client,
home Ethernet LAN). Windows preflight passed supported executable/player checks.
Relay reports peers[1,2]. Linux native log:
recordings/spawn-network-20261031-145804-613364.log, remote peer2 carID4222,
created owner0x8eaa9750, generation132, READY verified=yes. Later authoritative
remote position changed from(-2004.026,133.981,-3111.045) to
(-1996.005,134.199,-3094.458). This confirms Windows-to-Linux pose updates.
Both directions of visible movement still need explicit user confirmation;
visibility in both games is established. This is the first real two-PC test.

Initial failed overlap was Linux client's120s join timeout before Windows
joined. Restarted ONLY Linux client; existing Windows client then connected.
User added scoped UFW UDP20067 allowance from192.168.0.0/24 on enp0s31f6 to
192.168.0.135. Relay fh6-lan-relay remains running; native session active at
last check (~330s after spawn, automatic limit600s). No cleanup requested yet.
Use F7 in game for graceful removal, then allow60s final observation. Do not
stop native helper service while it owns a car/request. No automatic rejoin.
Next: brief slow drive/turn from each PC to verify movement both directions,
then disconnect/remove and check both games survive. Don't claim full multiplayer.


## Bidirectional real-PC movement PASSED — 2026-11-01 JST

User drove/turned from each PC and confirmed both directions work, with choppy
motion and occasional delay. Update lan-two-pc-visibility-20261101.json records
this milestone. Cleanup/disconnect verification still pending; F7 requested in
Linux game. Latest log at~423s after spawn remained READY, no native error.

Known causes to address next: 20Hz outgoing packets, direct application of
latest pose without interpolation/buffering, and existing1s clean-hook window
every10s that blocks network polling and movement. The native placement wrapper
also zeroes velocity each update. Don't attribute all delay to network latency.
Next improvement should instrument receive/apply cadence and interpolate
position/rotation with a bounded snapshot buffer, then re-test both PCs. Keep
normal native ownership/unload and clean-window protections until a replacement
is justified and verified. Broader work remains: peer rejoin, actual remote car
models, animation/collision authority, race/session state. Full multiplayer is
not complete just because bidirectional proxy movement works.


## First real two-PC trial PASSED — 2026-11-01 JST

Linux + Windows home-LAN trial: user confirmed cars visible on both PCs,
bidirectional movement/turning (choppy/delayed), and F7 in Linux removed both
extra cars. Linux native result: ready=yes removed=yes original_code=yes
callback_original=yes allocation_released=yes survived_60s=yes, exit0.
14391 applied poses over~472s; observed XYZ spans(15.054,0.408,18.346)m.
Yaw span6.224 crosses angle wrap; do not interpret it as actual rotation swept.
Read-only independent cleanup proof: recordings/lan-two-pc-cleanup-20261101.json
(player remains, proxy absent, both hooks/callback original). Windows native
cleanup log hasn't been reviewed, so stability certification applies to Linux;
Windows removal/movement is user-confirmed. Native host helper has exited.
The idle relay is being stopped after both peers left; start it again via
lan_session.py for the next session. No live native hooks/car remain on Linux.

Evidence: recordings/lan-two-pc-visibility-20261101.json and
recordings/spawn-network-20261031-145804-613364.log. Next engineering priority:
interpolation/buffering and measurements of receive/apply cadence, retaining
established cleanup. That historical result used the application hook; the
current route and its cadence measurements are documented in module-route.md.
