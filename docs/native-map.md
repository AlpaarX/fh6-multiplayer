# Native player map markers

Release: **4b5c0108fd3d**, combined with graphics UI releasead4801898116.
Status: implemented, fixture-tested, signed/published. User confirmed markers work on both PCs and both native maps.

## Runtime

The existing engine PostPhysicsUpdate callback reads the rendered remote proxy
position and heading. It owns two ordinary native MapElement objects on the game
heap. The HUD item selects the native vehicle/human/free_roam profile; the full
map item selects vehicle_out_of_universe/local_player_game_state free_roam.
The native full-map ordinary vehicle group excludes free_roam, so one profile
cannot cover both surfaces. These tags affect marker presentation only.

Native lookup269BD50 retains the default map context through its ordinary shared
reference. Constructor268B640, canonical strings268F690, tag append268C550,
geometry2691CC0, register2696D00, remove269E880, and destructor268C050 use their
original implementations. Eight entry fingerprints plus supported PE/layout
checks gate integration. Geometry changes hold the native context's recursive
critical section using the verified EnterCriticalSection/LeaveCriticalSection
imports. Native dirty handles notify existing views.

All element vtables and view callbacks remain native. Stock code39A84B0 also
constructs/registers plain MapElements without a data-source adapter. No player
session/ECS identities are fabricated and no physical car role is modified.
Markers provide icon position/heading; native player profile interaction and
hover names are not implemented by this controller.

## Cleanup

Stop is published independently of audio. Each native controller removes its
item, waits for any unexpected residual item reference, destroys the item, and
releases the context before acknowledging stopped. The host waits for both
acknowledgements before restoring/freeing its engine callback. Paused engine
updates defer cleanup until resume. A marker error leaves car/audio networking
running and is reported by NATIVE_MAP_STATUS. NATIVE_MAP_CLEANUP reports both
profile lifetimes. No native view retains a pointer into the helper mapping.

## Evidence

- make native-map-fixture: ASan/UBSan lifecycle and isolated captured native
  constructor/geometry/destructor code pass creation, movement, invalid pose,
  disconnect/reconnect, residual-view-reference protection and stop acknowledgement.
- python3 tools/run_spawn.py --module-fixture: actual relocated Windows callback and
  both marker profiles pass creation, movement, stop acknowledgement, removal
  and shared reference balancing, plus all existing module regressions.
- 49 networking/projection regressions pass.
- diagnostics/social/native-map-readonly-preflight.json verifies eight entries
  and default context identity in the running game, using O_RDONLY only.
- diagnostics/social/native-map-release-20261103/published.json records exact
  signed feed verification and Linux staging. No marker trial or injected marker
  calls were run against the user's active game by this session.

User confirmed visibility/following on both native surfaces on both PCs: "it works!"
Disconnect removal is fixture-tested; the user did not separately report that
check. Tire and impact audio remain deferred.
