# Server-owned car admission

Authenticated servers can enable `[economy] enforce_owned_cars=true`. The local
account preview enables it; the compatibility default is false. Legacy mode
refuses this setting. Enforced servers require the owned-car capability (bit4)
during negotiation and reject vehicle packets without a server-selected ledger
instance. Knowing a model number, changing a save or editing the displayed
balance cannot create that instance.

The client samples the existing native car's model, requests selection, and
withholds its vehicle announcement until authorization arrives. The server
resolves the instance under the authenticated identity's stable account and
persistent ledger namespace. It checks the exact instance/model again before
each pose and vehicle-specific auxiliary update. Revocation or a storage failure
withdraws the old remote car. Authentication and account-header polling continue.
Changing instances withdraws the prior remote vehicle. Reconnect requires fresh
selection. Selection itself never spends, grants or increments the ledger.

All selection traffic uses the existing authenticated session envelope. The
52-byte request is `<8s16sQI16s>`: `FH6CUQ01`, nonce16, stream64, model32,
instance16. Zero instance asks the server to choose an owned copy of that model;
nonzero requests an exact owned copy. The84-byte reply is `<8s16s16sQQI16sII>`:
`FH6CUP01`, session16, nonce16, stream64, revision64, model32, instance16, status32,
enforced32. Status is0/403/409/503. Denial or disabled enforcement returns zero
revision/model/instance. No account target, price, balance or native pointer is
accepted. The client binds replies to its pending nonce/session/stream/model,
renews every500ms and stops announcing after2000ms without fresh authorization.

Enforced sessions use stock remote models. Unapproved customization manifests and
chunks are withheld until a server-owned tuning/livery contract exists. Existing
unenforced sessions retain their previous customization behavior.

Live preview `f66ba1a9ea7b` verified the negative and positive paths:

1. Empty server garage: model3176 rejected with403; launcher shows **Car not owned
   on this server**. The native account header still shows level3/123,456.
2. A provisioned HTTP purchase at the host's catalog price25,000 commits one
   instance and revision2. An identical retry returns the same receipt; a forged
   price is400. The native header updates to98,456.
3. The running client automatically receives status0 for that instance; launcher
   shows **Car authorized**, without reconnect or a local save mutation.

Private evidence is in `diagnostics/account-ownership-live-20261106/`.
The actual C auth/selection code also passes an ASAN/UBSAN loopback UDP test
against the Python relay, including a malicious pose before selection.

This enforces multiplayer admission, not an authoritative driving simulation.
It does not stop offline Solo driving or turn native garage/save entries into
server assets. Native autoshow interception, server-only garage filtering,
delivery of a different model and per-instance customization remain unfinished.
The positive live check authorizes an already-loaded native model; it is not
evidence of native owned-car insertion. No release has been published.

## Read-only server garage pages (native filtering pending)

`FH6GIQ01` requests an authenticated inventory page with nonce16, expected
revision64 and cursor32 (`<8s16sQI>`). Revision `UINT64_MAX` starts at cursor0.
`FH6GIV01` replies with session16/nonce16/revision64/cursor32/total32/count32/
status32 (`<8s16s16sQIIII>`) plus up to50 `<16sI>` instance/model rows. Cursor must
be a multiple of50; limit4096. The largest payload is1064bytes. Count, revision
and rows use one read transaction. Status304 confirms an unchanged complete
revision,409 requires a restart after a revision conflict,413 refuses oversized
inventory and503 refuses unavailable storage. This backend endpoint neither
creates assets nor grants driving authorization.

Capability bit8 negotiates inventory polling independently of the existing
ownership bit4. The C client assembles every page of one revision before making
the cache available. It rejects mixed revisions, unordered or duplicate IDs,
invalid models, wrong sessions/nonces and malformed packet lengths. A complete
snapshot expires after2seconds without confirmation; leaving erases the cache.
Older servers without bit8 receive no inventory requests. This cache currently
has no native garage consumer: Xbox garage rows remain visible.
