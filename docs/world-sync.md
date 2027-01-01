# Shared destruction and tire marks

Active work requested 2026-11-04. Tire-mark source sampling, transport, and native
receiver are published in signed build `6c63b48d8992`. Local native replay is
user-confirmed; final one-game/simulated-host network integration passed. Shared destruction remains research work.
The existing AI policy is documented separately in [world-ai.md](world-ai.md).

## Required behavior

1. Breaking an ordinary world prop on either PC breaks the matching prop on the
   other PC; repeated or reordered messages must not break unrelated objects.
2. Shared broken-object state survives a late join and waits for the relevant
   world area to load. Native object pointers and runtime slots are local only.
3. Actual tire marks from the other player's driving appear on the road, with
   separate wheel trails and breaks when contact ends or the car teleports.
4. Disconnect, pause, streaming, and car replacement preserve native ownership
   and allow normal cleanup. User performs all game input.

## Confirmed read-only observations

Evidence is in `diagnostics/world-sync/`, captured from supported game PID 5449.
The executable timestamp and image size were checked before capture. Initial
observations used read-only process access. Subsequent isolated tire-mark probes
used validated native registration, submission, and cleanup paths.

* Simulation vtable RVA `64b0cf0`; `simulation+378` identifies a world object
  manager with vtable RVA `64d4c28`. Its pointer slots start at `+390`, occupancy
  bits at `+93b0`, and highest slot at `+9884`. The first capture contained 1,869
  occupied objects, all with observed state `+140 == 0`.
* Those objects had vtable RVA `64d4b00`. Fields `+110`, `+120`, `+140`, and
  `+1c4` participate in native lifecycle operations. Their meaning is still being
  traced; none is established as a cross-PC object identifier.
* The native repair path includes RVAs `968910`, `a9ace0`, and `aa43c0`.
  `a9ace0` iterates occupied bodies; `aa43c0` removes native state and may issue
  queued notifications. These are evidence for tracing, not approved replay APIs.
* Global RVA `a8ac050` identifies the skid manager (vtable RVA `6b91b78`). It
  has 42 registered physics slots at `+8`, stride 16. The current local physics
  object matched slot 0. Per-wheel trail records start at `+2b0`, stride 80,
  with six possible wheel records per registered car (car stride 480).
* Native RVA `2a53920` updates a registered car's marks; `2a55ac0` consumes a
  wheel submission; `2a55aa0` sets a wheel trail field. `2a51650` unregisters a
  physics object and must not be mistaken for a mark builder. Native queuing,
  bounds, submission values, and reset semantics still need verification.
  The producer interface is at `manager+156540` (vtable RVA `6b91ab8`).
  Its submission entry `2a56040` allocates a 144-byte native job and copies the
  full 128-byte wheel payload into it; its stop entry is `2a55fb0`. Offline
  decompilation confirms the copy, not that network replay is safe. Payload
  fields include a local car slot and wheel index, wheel-edge geometry, material
  values, normal, contact position, tangent, and a reset flag. Rewrite local
  identities and validate geometry/materials before any future replay.

## Observer

From the game installation directory, with the current Linux game PID:

```sh
python3 tools/watch_world_effects.py --pid PID --seconds 90 \
  --output multiplayer/recordings/world-effects-UNIQUE.jsonl
```

The observer opens `/proc/PID/mem` read-only. It validates process and manager
identity, bounds slot reads, rechecks ownership, and records object additions,
removals, state changes, and local-car wheel mark changes. It never applies or
replays them. A streamed or replaced local car requires a new capture.

## Capture and replay results

The controlled fence capture linked fractured children to 14 unique original
props through native ancestry records. Runtime slots and placement references
can be reused and are not established cross-PC identifiers. Evidence:
`diagnostics/world-sync/fence-events-20261104.jsonl`.

Actual local trail records and paired native vertices were recovered. A bounded
15-second native replay submitted eight bright mark points and four stops; the
user confirmed visibility. Owned registration was released, original callbacks
restored, allocation released, and the game survived 60 seconds. Evidence:
`diagnostics/world-sync/skid-live-report.json`.

Source sampling, strict 640-byte stream-bound packets, receiver-local physics
registration, seeded trail geometry, timeout stops, and disconnect cleanup are
implemented. No pointers or local slots are transmitted. Five offline native
fixtures pass, including captured producer/register/unregister machine code,
geometry validation, and source-to-receiver cleanup. The Python suite passes
77 tests with one optional test skipped; the Windows module fixture also passes.

The first network integration attempt failed its
native health check before creation while trainer work shared the game. Another
attempt was refused by the native session mutex. After the trainer exited,
callbacks passed, but the arbitrary test car ID resolved to an unavailable model;
that attempt cleaned up normally. Using the loaded local model then delivered
eight network frames and produced 64 native submissions, followed by four stops
and registration removal without errors. The helper exited normally, allocations
were released, original callbacks were restored, and 60-second survival passed.
Evidence: `diagnostics/world-sync/network-live-local-model-20261104/`.
Keep trainer edits intact and never bypass the shared native session lock.

## Remaining gates

The isolated local replay diagnostic has a staged-only fixed-layout repair and
relocated callback/entry checks; see [skid probe](skid-probe.md). Its current
buildability does not add a new live gameplay confirmation to the historical
results above.

Final combined-build tire-mark delivery and 60-second cleanup passed, preserving
trainer changes. Build `6c63b48d8992` is published for two-PC testing; live HTTP
manifest, signature, both executables, and ZIP matched exact published bytes.
Evidence: `diagnostics/world-sync/release-20261104/published.json`.
Two-PC visual confirmation remains outstanding. Establish
stable prop identity and a validated native break request before implementing
destruction messages, deduplication, late-join history, and streaming retries.
Rendering-only hiding is insufficient because collision must agree.
