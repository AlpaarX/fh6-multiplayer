# Server AI control

The host role is reserved for a loopback connection to the hosting launcher.
Both the native and Python relays reject LAN clients claiming peer 1, including
before the real host joins and after a host timeout. The shared room key permits
joining; it does not grant remote host authority. World rules also require the
registered host endpoint and stream. Guest rules and unknown administration
packet kinds are dropped by the server before forwarding. Time, weather and
money administration packet types are not implemented; unknown kinds are refused
for every peer. The standalone trainer edits its own game's local state and
has no server command channel. These checks do not prevent local memory edits.

Published in signed update **7ec8a215b5f3**. Install it on both PCs through **Check updates**.

The host can control all civilian traffic and Drivatars from in-game chat:

| Command | Behavior |
| --- | --- |
| `/npcs off` | Block AI spawning and clear existing AI once on each connected PC. |
| `/npcs on` | Restore normal AI spawning. |
| `/npcs status` | Show the requested setting and application status. |

Press **Y**, type the command, and press **Enter**. Only the host can change the setting. The host's choice is saved as `[server] disable_npcs=1` or `0` in its launcher configuration and applies to later joins. Guests follow the host; their own saved settings do not override it. Both PCs need a client supporting this feature.

The setting works while the host is alone. Disabling AI preserves the local player and multiplayer remote cars. Disconnecting restores the game's spawning behavior; the saved host preference remains available for the next server session. While paused, native changes wait for resume, including restoration needed to finish disconnecting.

This controls AI locally on each participating PC. Shared NPC simulation and synchronized object destruction remain separate work.

## Native implementation

The native spawning service owns named `TrafficSpawning` and `FestivalSpawning` blocker sets. The helper inserts its own unique key through the game's native API. Once both blockers are confirmed, it invokes native traffic and festival cleanup once. It removes only its own keys when restoring spawning, leaving unrelated game blockers intact.

The policy uses an independent update route on the spawning service. The ordinary remote-player route remains available for car creation, movement, audio, and maps. No NPCs are repeatedly deleted each frame. Native cleanup and blocker removal complete before the route is restored and its memory released.

Host rules and acknowledgements bind to the current host, recipient stream, and policy revision. Rules are retried for delivery and late joins. A guest reports applied only after the backend confirms the setting and a read-only check finds no active native AI vehicles. A failed or unsupported backend reports that status instead.

## Validation

The user confirmed that traffic and Drivatars disappeared during the native test and returned after restoration. The [native cleanup report](../recordings/spawn-gates-20261103-144738/report.json) verifies blocker removal, original hook restoration, allocation release, and 60 seconds of game survival.

The [local network integration report](../recordings/world-network-live-20261103-151314/report.json) covers server rules off/on/off, acknowledgements, a live remote-car proxy throughout toggles, and host-disconnect restoration. Both native routes were restored, the helper exited successfully, and the game survived the final 60-second check. This used one real game and a simulated host; two-PC confirmation is still outstanding.

Native fixtures cover ownership, foreign blockers, partial application, lease expiry, pause deferral, cleanup, the actual captured native string-hash ABI, and independent player/world routes. Session fixtures cover host permissions, persistence, recipient/revision binding, unsupported status, and disconnect reset.
