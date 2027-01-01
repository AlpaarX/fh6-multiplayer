# Buffered multiplayer motion — 2026-11-01

Implemented the first smoothing pass and removed the multiplayer session time
cap. The previous10minute limit bounded the early live prototype experiments;
it was not a requirement of the relay, car allocator, or native cleanup.

## What changed

- Pose packets remain wire-compatible112byte datagrams. Each receiver retains
  up to32 snapshots with its own invariant-TSC arrival timestamps. No clocks
  are compared across PCs. A100ms presentation buffer absorbs packet jitter.
- The host publishes three neighboring position/quaternion snapshots. The game
  interpolates them on every existing engine post-physics update, even between packet
  arrivals. Position uses linear interpolation; rotation uses normalized
  quaternion interpolation with shortest-arc sign correction. This avoids the
 179-to-minus179degree yaw wrap and preserves an orthonormal orientation basis.
- A pending/claimed/consumed handshake transfers the whole snapshot view into a
  separate native playback buffer. The host doesn't write that playback copy.
  Duplicate views aren't republished. Existing aligned one-shot pose handling
  remains available for legacy fixtures. Invalid quaternion/count input fails
  closed and follows native removal.
- The sender's50ms deadline advances on cadence rather than restarting after
  every host poll, avoiding the old50ms-check/20ms-sleep quantization toward
  ~16.7Hz. Networking now polls at10ms in network mode. Queued packets are
  coalesced to their newest valid pose instead of animating a backlog. The
  one-second clean-hook interval also polls networking, so it no longer adds
  a one-second receive/send stall. Large gaps/teleports reset interpolation.
- Network mode no longer times out while waiting for a peer or automatically
  removes a car after10minutes. Disconnect/F7, peer departure/3second silence,
  game/player changes and native failure cleanup still stop a session. Existing
  native3second host lease and bounded asynchronous loading remain in force.
  Standalone spawning/airbreak diagnostic limits weren't removed.

## Known limitation

The network client now uses the [engine callback route](module-route.md).
This keeps applying poses without periodically replacing original instruction
bytes or the integrity callback. Local 30-second and two-minute movement trials
had maximum observed update gaps of 84 and 89 ms. The legacy application hook
still keeps its original maintenance protocol for diagnostic comparisons.

The presentation buffer deliberately adds 100 ms latency. Native placement
still resets proxy velocity; animation and physical authority need further work.
The new route has been live-tested on Linux with a simulated peer. Updated
Windows reception and bidirectional feel still need a fresh two-PC test.

## Verification and evidence

24Python tests passed, including C-backed smoothing tests for injected packet
jitter, continuous position steps,100ms buffer delay, shortest rotation through
180degrees, orthonormal basis, gaps/teleports, ring capacity and pause holding.
The C tests compile and call the actual shared pose_smoothing.h implementation.

The native in-process fixture also passed: one published frame continues to
move the car on multiple application updates without another network packet;
cancellation immediately stops interpolation and unloads the retained extra
car. A simulated24hour elapsed-time policy test confirms network sessions
have no duration cap, while standalone diagnostics remain bounded. PIC code
was built with -Oz to keep code in the existing first4096byte executable page;
control offsets/active-counter placement and8192byte allocation were preserved.
The complete ABI/ownership/lifecycle suite passed with that generated blob.

Bounded live test:
recordings/network-test-20261101-104031-878660.log and matching.json.
1592native pose applications; observed XYZ spans(2.282,0.083,3.215)m;
0.360rad yaw span. Peer LEAVE triggered native unload, code/callback restored,
allocation released, game survived60seconds, native exit0, verified_motion=True.
Independent O_RDONLY proof: recordings/smoothing-cleanup-20261101.json confirms
original player present, created proxy absent, both hook sites/callback original.
No user visual assessment was recorded at packaging time; don't claim one.

## Delivery

Linux desktop shortcut opens the new immutable GUI/helper build automatically.
Windows: close/disconnect the previous launcher normally, extract the updated
ZIP into a new folder, and open ForzaMultiplayer.exe. Package:
build/forza-multiplayer-windows.zip. The room key/address are unchanged. Both
receivers need the new helper for smoothing in both directions; the old sender
is still wire-compatible. Download service fh6-launcher-download serves only
this ZIP on the previously allowed LAN TCP8765 for4hours. See its journal for
the current capability URL. No firewall/router settings were changed.

## Sender-timed driving update — 2026-11-02

The 216km/h local receiver benchmark reproduced large apparent speed changes
with the original arrival-timed interpolation. A steady 60m/s source appeared
between45 and90m/s under a repeating1..27ms transit-delay pattern and60Hz receiver
polling. Batched or missing updates introduced short holds and catch-up spikes.
This measures the receiver math, not a captured game's frame rate.

New clients append a bounded unsigned microsecond sample timestamp to the
original112-byte packet. The timestamp comes from QueryPerformanceCounter;
no wall-clock synchronization is required. The updated relay accepts112/120-byte
poses and strips the extension for peers that announce legacy poses. Cached
joins, departures, stream checks and auxiliary chat retain their existing rules.
Both the host GUI/relay and helpers should update before a two-PC retest: older
relays cannot receive the120-byte extension. The updater installs UI and helper
together. Windows Check updates; Linux disconnects then closes/reopens its local
launcher. Do not update/terminate an owner during cleanup.

The receiver maps sender timestamps into its local invariant-TSC domain, using
a rolling minimum of transit offsets and a bounded0.05ms-per-packet phase change
to track clock drift. Every accepted timed sample in a received batch is kept;
legacy input retains newest-pose coalescing. Clock epochs may differ; repeated
or backward source stamps are rejected and long gaps reset the timeline. This
leaves the existing100ms presentation delay in place.

A short prediction segment can bridge one additional50ms interval, with a5m
maximum displacement and bounded quaternion prediction. Prediction stops at
that endpoint; longer interruptions hold there until data returns. An on-time
stop does not overshoot. A delayed stop can still produce a bounded prediction
error, and longer losses can still stall; this is not physics authority or a
complete network-quality solution. Native PoseFrame ABI and game callback code
are unchanged; host code supplies ordinary position/quaternion snapshots.

Run the standalone benchmark without a game:

`python3 tools/benchmark_pose_jitter.py --output /tmp/pose-jitter.json`

It compiles and invokes the real shared C implementation at216km/h, simulating
straight motion, turning, delayed/batched packets and missing updates. The
20-second cases compare the old arrival timing with the new sender timing.
In the deterministic straight jitter case, speed standard deviation fell from
18.367 to0.00334m/s. The tested batch/loss cases had no hold frames after the
change. These exact numbers describe the synthetic traces only.

Tests cover different clock epochs,200ppm drift in both directions,3GHz TSC,
invalid/backward timestamps, legacy transitions, pause reset, bounded prediction,
and on-time stops. Compiled Windows relay tests verify timed forwarding and
legacy downgrade over real UDP, and reject malformed timestamp extensions.

The local integration runner now supports deliberate network jitter:

`python3 tools/run_network_test.py --background --seconds 30 --packet-jitter`

This uses only the existing bounded1.5m/0.18rad simulated motion8m ahead; it does
not send a216km/h car through the live world. The flag enables1..27ms delays and
three-pose batching. Live logs expose `timed=`, `batched=` and `prediction_ms=50`;
the runner requires actual timed reception before reporting a jitter-test pass.
The native normal unload and60-second local stability watch remain mandatory.

## Local driving-follow trial

The earlier low-speed live trial only verified transport, native motion and
cleanup. The user could not judge road-speed jitter from that trial; its JSON
now explicitly records driving_smoothness_verified=false.

`python3 tools/run_network_test.py --background --seconds 90 --packet-jitter --follow-player`

Start parked in Solo with multiplayer disconnected. Once the proxy appears,
drive normally and spend at least10seconds at100..200km/h. It echoes outgoing
local poses12m ahead and4m right in car-relative coordinates, preserving the
original sender timestamp. It therefore moves with the driving player and stays
near the camera, instead of leaving a parked observer behind. Network delays
mean its visible offset is approximate, especially while accelerating/turning.

The simulated peer bootstraps its timed capability to obtain the cached local
pose. It sends at most once per new source sample, rejects stale/replayed source
data, and leaves when the local source leaves or goes stale. It measures source
speed from position/timestamp differences. A proof can qualify as a road-speed
trial only after at least5continuous seconds above100km/h; parked/slow runs or
teleports cannot satisfy that condition. Straight-road driving does not require
the old sinusoidal yaw-span criterion. The normal native unload and60-second
local stability watch remain. F7 ends the trial early.

Follow-player unit tests and a real UDP subprocess test verify offsets through
turns, exact source timestamps, speed qualification, identity isolation,
replay/backward-time rejection and source loss. These do not by themselves
verify on-screen road-speed smoothness; record the user's visual result after
the live driving trial.

## Road-speed visual failures and diagnostic controls

The follow-player trial `network-test-20261102-034420-459915` qualified at road
speed and passed its native lifecycle checks, but the user reported it very
jittery. The sender-timed update is therefore **not a verified driving-smoothness
fix**. A lower-level native-setter comparison `040354-131880` was slightly better
but retained the same symptoms. Its automated movement/cleanup succeeded; its
visual goal failed. These results are recorded separately in each JSON.

Experimental `--continuous-pose` replaces the transition/reset wrapper with
preflight-validated native position/orientation setters. Experimental
`--local-reference --follow-player` instead reads the current local transform in
the same game callback and copies it to the retained proxy at the same offset.
This bypasses host/network pose sampling for motion, while keeping ordinary
session lifecycle. It validates retained-source membership and holds/releases
its reference for the read; it writes only proxy transforms. Both controls use
the existing third executable helper page and preserve the first callback page
byte-for-byte. Neither is enabled in normal launcher sessions.

The direct-reference control is intended to distinguish source/timing problems
from proxy rendering/integration problems. It is not itself multiplayer motion
and cannot be published as a multiplayer fix merely because it looks smooth.
