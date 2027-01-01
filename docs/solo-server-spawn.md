# Solo dedicated-server join spawn

A dedicated server's first player can now queue a local join placement without
creating or waiting for a remote car. This is a source implementation with
relocated native fixtures; the real-game behavior has not been tested.

## Verified callback context

The implementation reuses the existing CarModule `PostPhysicsUpdate` route:
original primary vtable RVA `694ee88`, slot 7 (`+38`), saved callback `1a6c6e0`.
The [existing dispatcher investigation](post-physics-dispatch.md) identifies that
method and its native frame dispatch; [module-route.md](module-route.md) records
the established forwarding, ownership and release checks. Placement uses the
same preflight-fingerprinted native wrapper at `2abd8d0` and the same local
car/physics/info-generation/membership/reference checks as the existing join spawn.

The spawning-service Update callback at `2174fb0` and the independent trainer's
WeatherModule Update callback are different contexts. Neither is used to invoke
this placement wrapper. Their existence does not prove that arbitrary local
physics calls are safe there.

## Lifecycle

The ordinary host world-control tick drives an independent temporary CarModule
observer while authenticated spawn is pending and no remote player is present.
The command has the explicit `SP_LOCAL_ONLY` state. That state is inert in the
remote-car state machine: there is no descriptor, factory request, model import,
remote car, map, skid or audio setup. The existing native callback forwards its
original receiver/float argument and preserves the original return before
executing the local-placement controller.

The observer is created only after local pose readiness, unpaused state, current
player/simulation identity, exact callback/table identity, native wrapper bytes,
and the existing supported executable checks. Network messages supply only the
validated destination and the server epoch/revision; local readers resolve all
native pointers and method addresses.

A pending placement uses the existing state handshake: pending (1), native
claimed (2), complete (3), refused/cancelled (4). It waits during pause, validates
current simulation membership and the owner/physics/info generation again,
retains the native owner around the synchronous wrapper call, and releases it
before publishing completion. Native transforms are also checked for finite
bounds and an orthonormal right-handed basis at use time.

Completion is bound to the exact authenticated epoch/revision. Identical control
retransmissions cannot requeue it. If pause or peer arrival occurs just after
placement, the host consumes that existing completion before handing off. Newer
revisions cancel/drain the old observer before starting a new request; an old
completion never completes a newer revision.

A joining remote player causes cancellation/drain, original-vtable restoration,
and guarded release of the temporary observer before ordinary remote playback
can clone the same CarModule instance. After restoring the original vtable and
proving callback quiescence, release copies the final join result into host-only
route state before freeing the mapping. Close consumes a matching completed
result even when the native call finished during drain; this prevents replay on
remote-route handoff. If placement had not completed, the
existing remote-car path can consume the still-pending server spawn instead.
Independent AI policy retains its separate spawning-service callback throughout.

Disconnect, F7, server stop, lease loss and native refusal stop further solo
submission. Cleanup cancels unclaimed work. A placement already claimed is
synchronous and may finish; its callback mapping and references remain owned
until the existing active/PC/register/stack quiescence checks permit release.
No helper is force-terminated. Native refusal is reported for that revision and
is not silently retried indefinitely.

## Build and offline verification

From the multiplayer directory:

```sh
make client spawn
python3 -m unittest tests.test_solo_spawn tests.test_dedicated_control tests.test_world_policy tests.test_session_protocol -v
```

The new fixture relocates the actual generated module blob into a separate host
process, supplies synthetic native objects and a test-only GS thread identifier,
and invokes the complete callback trampoline. It checks original arguments and
return, zero remote-car/request creation, same-request idempotence, pause/resume,
stale generation, missing membership, changed simulation, invalid transforms,
pre-claim cancellation, expired lease, retained references, and an in-flight
claimed placement that holds the active counter until it drains. A second fixture
executes the actual host close lifecycle through a deterministic cleanup seam:
its claimed request completes during drain, and only the matching live
session/revision is acknowledged once. Cancellation, stale epoch/revision,
server stop and lease loss cannot acknowledge a different placement. No game process
or real native placement API is opened by these fixtures.

The SpawnCommand layout and 32 KiB module allocation are unchanged. Generated
resume/active/context offsets remain 4096/4132/4352; independent world control
remains at 29696. Local-only handling lives in the existing remote-code region,
preserving the first callback code page's fixed boundary.

## Live acceptance still required

On a matching client/server preview, user-operated tests must confirm a first
player spawns alone, paused/loading joins defer, peer arrival does not duplicate
placement, and disconnect restores both callback routes with normal cleanup and
post-cleanup survival. A source build and synthetic callback fixture do not prove
those behaviors in the game. Runtime Xbox/server-profile switching remains a
separate unfinished feature.
