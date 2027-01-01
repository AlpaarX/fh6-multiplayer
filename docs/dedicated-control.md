# Authenticated dedicated world policy and join spawn

The native client consumes the exact protocol-2 control defined in
[admission-protocol.md](admission-protocol.md). Control is accepted only after the
transport validates the connected server, session, outer sequence, exact length,
and HMAC. A remote player's slot or stream never establishes server authority.
This implementation does not encrypt traffic or establish Internet readiness.

## State and acknowledgement

`src/session/dedicated_control.h` validates the 100-byte `FH6CTL02` state and
produces the 44-byte `FH6ACK02` acknowledgement. Its binding consists of the
admitted server process epoch and this client's local pose stream. Revision zero,
wrong binding, stale revisions, and conflicting same-revision state are refused.
Identical retransmissions do not requeue a completed spawn or reset native status.
Transforms must be finite, within existing world bounds, orthonormal, and
right-handed, including when spawn is disabled.

A newly accepted revision starts with pending world and spawn status. World
success is acknowledged only when the existing native backend reports applied
with actual flags matching desired flags. Unsupported/failed results remain
explicit. Spawn success is acknowledged only after the existing native callback
reports completion for the exact server epoch and revision. A refused native
placement reports failed and is not retried for that same dedicated revision.
Acknowledgements are sent through authenticated transport at most once per tick
and on a 250 ms cadence; the server can resend state while a client is alone.

## AI ownership and cleanup

Dedicated policy is stored against the authenticated server session. The existing
independent world callback route applies the policy even when no remote car or
other player exists. Both assigned slots follow the same path. Another player's
leave or timeout does not remove the server's AI policy. Client `/npcs on`,
`/npcs off`, and `/setspawn` commands do not gain administration from slot 1.
`/npcs status` reports the server-owned choice and local confirmation.

Authenticated server stop requests ordinary session cleanup. Server lease loss,
unrenewed authorization expiry, and normal disconnect follow the existing native
ownership/unload path, which releases the client's own named AI blockers and
retains memory while callbacks/resources still own it. Legacy host policy and
auxiliary packets remain on their original path; authenticated sessions reject
peer-originated legacy world/spawn controls.

## Join spawn, including the first player

Coordinates enter the existing join-spawn queue, never a pointer or game method
from the network. Native application revalidates the local player, physics,
info generation, simulation membership, retained references, and transform.
Pause/loading and stop checks remain in force.

While alone, the client now uses a temporary placement-only observer on the
previously verified CarModule PostPhysicsUpdate callback. It creates no remote
car/model resources. The observer is drained and its original vtable restored
before a remote-car route takes ownership of that same instance. Release captures
a final placement result after quiescence but before freeing memory, preventing
same-revision replay if placement completes during peer-arrival handoff.
See [solo server spawn](solo-server-spawn.md) for exact context and evidence.

The independent AI spawning-service callback does not invoke the placement API.
A newer revision cancels/drains old unsubmitted work; an already claimed native
call may finish but cannot acknowledge a different epoch/revision. Disabling
spawn cannot undo a placement already claimed by the native callback.

Relocated PIC and host-handoff fixtures pass. First-player placement, pause,
peer arrival, and cleanup still need user-operated in-game acceptance; source
implementation is not a live behavior confirmation.

## Verification

Run from the multiplayer directory:

```sh
python3 -m unittest tests.test_dedicated_control tests.test_world_policy tests.test_session_protocol -v
```

The new fixture compiles the actual codec and world/spawn networking headers
against deterministic I/O seams. It checks both slots, malformed and stale
controls, epoch/local-stream isolation, pending/applied/unsupported status,
idempotent retransmission, peer departure, server lease/stop restoration,
refusal of player-originated controls, and mapped spawn completion status.
A wire-parity check also generates state through the actual Python server and
decodes it with the compiled native codec, then unpacks its native ACK through
the server ABI. Existing world and session tests retain legacy protocol coverage.

This is host-side compiled logic verification. It does not demonstrate a real
native AI change or spawn in a game. The existing native join-spawn fixtures
exercise generation/membership/invalid-input refusal and retained references;
a production build proves compilation, not two-PC or Internet behavior.
Live input is user-operated, and no live game writes were performed for this
change. Runtime server-profile switching remains separately unavailable; normal
startup stays Xbox mode. See [profile transition requirements](session-profile-transition.md).
