# Dedicated admission protocol 2 — implementation contract

This protocol adds provisioned per-player authentication and authenticated UDP
payloads. It does not encrypt traffic or establish public-production readiness.
All integers are unsigned little-endian; exact lengths are required. Existing
schema-1 private legacy mode remains explicitly selectable and unchanged. Never
fall back from requested authenticated mode to legacy after failure.

## Provisioning and negotiation

Each player has a random 16-byte identity and separate random 32-byte key,
provisioned by the server owner through a private file/environment. Identities
and slots never grant administration. Revocation/disabled identities are denied.
The server validates protocol 2 and the supported game's SHA-256 before assigning
a slot. The supported build digest matches `src/native/process_support.h`.

| Message | Exact layout | Bytes |
| --- | --- | --- |
| Hello | `FH6HEL02`, identity[16], client_nonce[16], protocol:u32=2, game_sha256[32] | 76 |
| Challenge | `FH6CHL02`, client_nonce[16], server_nonce[16], cookie[32] | 72 |
| Proof | `FH6PRF02`, hello bytes[8:76], server_nonce[16], cookie[32], proof[32] | 156 |
| Accept | `FH6ACC02`, client_nonce[16], server_nonce[16], session[16], slot:u32, server_epoch:u64, room[16], proof[32] | 116 |

Client proof is HMAC-SHA256(player_key,
`FH6MP-client-v2` || complete_hello || server_nonce || cookie).
Server proof is HMAC-SHA256(player_key,
`FH6MP-server-v2` || accept_without_final_proof).
Client checks both nonces, proof, nonzero epoch/session, and slot 1..2 before
using any accepted field. Server uses a random process epoch and opaque cookies;
challenges are source-address-bound, short-lived (5 seconds), single-use except
idempotent retransmission of the same accepted proof, and memory/rate bounded.
Live duplicate identity login cannot displace a session. Failed handshake uses a
bounded timeout and allocates no native game objects.

## Authenticated payload transport

Derive independent keys using HMAC-SHA256(player_key, label || client_nonce ||
server_nonce || session), with ASCII labels `FH6MP-c2s-v2` and `FH6MP-s2c-v2`.
Envelope: `FH6SEC02`, session[16], sequence:u64, length:u32, payload[length],
HMAC-SHA256(direction_key, all preceding envelope bytes). Header is 36 bytes,
tag 32 bytes, payload is 1..1076 bytes. Sequence starts at 1 and strictly
increases independently in each direction. Validate tag/session/source/length
before advancing receive sequence or renewing leases. Retries use a fresh outer
sequence; old/reordered outer packets may be dropped. No raw gameplay/control
packet is accepted by an authenticated server/client. Direction-separated keys
prevent reflection. Idle sessions expire after 3 seconds. Authorization expires
after 10 minutes unless explicitly renewed through the authenticated extension
below; renewal preserves the existing transport keys and sequence counters.

Inner pose and auxiliary formats remain unchanged. Their room/slot/stream must
match the admitted session. Server serializes outgoing payloads separately for
each recipient and never forwards client-supplied server-control payloads.
The legacy room key is not an authentication credential in protocol 2.

## Authenticated capability agreement before native creation

Current clients complete an additional bounded exchange after verifying Accept,
before `net_authenticate` succeeds or `NETWORK_READY` is emitted. These are inner
payloads in the existing authenticated envelope; source/session, directional HMAC
and strictly increasing outer sequence checks still apply. HELLO/ACCEPT layouts
and legacy protocol 1 are unchanged.

| Payload | Exact layout | Bytes |
| --- | --- | --- |
| Capabilities request | `FH6CAP02`, nonce[16], version:u32=1, supported:u32, required:u32 | 36 |
| Capabilities reply | `FH6CPO02`, nonce[16], version:u32=1, server_supported:u32, selected:u32, status:u32 | 40 |

Bit 0 (`1`) advertises authenticated server world-control transport. Bit 1 (`2`)
advertises automatic authorization renewal. Current client supported and required
masks are both `3`; current server supported mask is `3`. These claims describe
implemented protocol behavior, not verified native gameplay or profile APIs.
The server chooses `selected = client_supported & server_supported`. Status is
`0` when all required bits are selected, `1` for missing required support, or `2`
for an unsupported negotiation version or required bits absent from the client's
own supported mask. Zero nonces and malformed lengths are rejected.

The client uses its nonzero admission nonce as the request correlation value;
the derived session envelope binds the exchange to this admission. It accepts
only that nonce, version 1, status 0, the exact intersection and all required bits.
Unknown future server bits are harmless when the required current bits agree.
Valid signed incompatibility produces an explicit capabilities error; unrelated,
wrong-nonce, forged, reflected, replayed or malformed replies cannot grant readiness.
Requests retry every 250 ms with fresh outer sequences for at most three seconds.
The admission itself has its separate three-second bound. Stop/cancel requests
are polled throughout; no game-native object is created by either exchange.

Capability queries are stateless and idempotent. They refresh only the idle lease;
they do not enable pose streams, extend authorization, alter server policy,
reassign slots or grant administrative rights. A failed/cancelled agreement sends
a best-effort authenticated Close, erases transport/room/renewal state and refuses
connection before native work. If that datagram is lost, the normal three-second
idle expiry releases the slot.

Compatibility is deliberately asymmetric: a new server still accepts older
protocol-2 clients under their existing tested behavior, but a new client refuses
an older server that never answers this exchange. Use a matching updated pair;
there is no fallback to legacy or to a fixed-ten-minute session. A server that
advertises support and later fails renewal still triggers ordinary bounded expiry
and cooperative native cleanup. Advertisement does not replace runtime checks.

## Dedicated server control

| Payload | Exact layout | Bytes |
| --- | --- | --- |
| State | `FH6CTL02`, epoch:u64, revision:u64, recipient_stream:u64, flags:u32, spawn_enabled:u32, position[3]:f32, basis[12]:f32 | 100 |
| Acknowledge | `FH6ACK02`, epoch:u64, revision:u64, recipient_stream:u64, world_status:u32, actual_flags:u32, spawn_status:u32 | 44 |

State requires admitted epoch, nonzero revision, exact current local pose stream,
flags 0/1, spawn_enabled 0/1, finite validated transform and right-handed basis.
World status uses existing WORLD_PENDING/APPLIED/UNSUPPORTED/FAILED (0..3).
Spawn status is 0 pending/not-applicable, 1 applied, 2 unsupported, 3 failed.
Same-revision identical state is idempotent; same-revision conflicting state and
older revisions are rejected. Server repeats desired state every 250 ms until
acknowledged and continues heartbeat/state delivery while alone. ACK never grants
administration. Spawn is queued once per session/revision and applied through the
existing validated native update context, preserving pause/loading/cleanup gates.
First-player placement while alone uses the temporary verified CarModule
post-physics observer without creating a remote car. It drains before remote
playback takeover and consumes matching completion once. Relocated fixtures pass;
actual solo/two-PC placement remains unverified. See [solo placement](solo-server-spawn.md).

World policy belongs to the server session and survives another player's leave.
Server stop/lease loss restores local policy through normal cleanup. No peer ID,
remote player pose stream, or claimed host flag establishes dedicated authority.
Profile switching remains separately unavailable; normal startup stays Xbox.

Explicit authenticated close is the exact inner payload `FH6BYE02` (8 bytes).
An inner pose LEAVE only removes that player's presented car; it must retain the
admitted session/slot during loading. Server control continues every second after
final ACK (every 250 ms while pending), independently of another player.

Schema 2 requires `[access] mode=authenticated` and `players_file=players.json`.
The private registry is strict JSON `{"schema":1,"players":[{"identity":"32hex",
"key_env":"PLAYER_KEY_ENV","enabled":true}]}`. Keys are 64-hex environment values;
unknown/duplicate fields are rejected. Registry reload failures revoke sessions
instead of retaining stale authorization. Schema 1 remains legacy only.

HMAC construction and known-answer vectors are checked against
[RFC 2104](https://www.rfc-editor.org/rfc/rfc2104) and
[RFC 4231](https://www.rfc-editor.org/rfc/rfc4231). Passing those primitive tests is
not a security audit of this application protocol.

## Automatic authorization renewal (protocol-2 extension)

Renewal uses authenticated inner messages on the existing transport. It preserves
session ID, assigned slot, pose stream, server epoch, world/spawn revision,
traffic keys and monotonically increasing outer sequences. It does not repeat
admission or touch native objects. Registry revocation/key-change checks and the
three-second idle lease remain in force. Long-term player keys stay erased from
the native client after admission.

| Payload | Exact layout | Bytes |
| --- | --- | --- |
| Renew request | `FH6REN02`, nonce[16], counter:u64 | 32 |
| Renew acceptance | `FH6RNO02`, nonce[16], counter:u64, remaining_ms:u32 | 36 |

Each session starts with a 600-second authorization deadline and counter 0.
The client starts renewal 60 seconds before its current deadline, chooses a new
nonzero random nonce, increments the last confirmed counter, and retries every
250 ms in fresh outer envelopes. It continues ordinary networking and native
lifecycle work while awaiting acceptance. Never block game/session polling.

Only a valid authenticated request from the admitted address/session with its
already-bound pose stream may renew. Counter must equal the last accepted +1;
new renewals must be at least 30 seconds apart, including the first renewal
after admission. Acceptance sets the server's
separate authorization deadline to now+600 seconds without rewriting the original
admission creation time. A duplicate exact last counter+nonce returns acceptance
with the current remaining lifetime, but never extends the deadline again.
Older/conflicting/skipped counters, zero nonces, malformed lengths, expired or
revoked sessions are rejected. Normal gameplay/ACKs do not extend authorization.

The server reports integer milliseconds remaining against its own monotonic
clock (1..600000), so retrying a lost response does not restart another 600 seconds
on the client. Client accepts only its pending nonce+counter in a verified server
envelope, clears pending state once, and sets its deadline to local now+remaining_ms.
Unsolicited/duplicate/wrong responses cannot reset the deadline. Retain strict
outer replay checks; never reset send/receive sequence counters on renewal.
If renewal never succeeds, retain the original bounded expiry and cooperative
native cleanup. Older protocol-2 clients still expire after ten minutes when
connected without renewal. Current clients require explicit renewal capability
agreement before readiness, so old servers without negotiation are refused
before native creation rather than running until that old deadline.


Implementation checks cover real native-C/Python UDP renewal with lost and
duplicate responses, repeated logical renewals beyond the original ten-minute
boundary, revocation, expiry, and packet-counter exhaustion. Nonce-source failure
retries are bounded to one attempt per 250 ms. Exhausted transport counters close
only the affected session without reset or a server-wide exception. No in-game
long-duration or Internet result is implied by these offline checks.
