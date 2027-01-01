# ForzaLuna movement reference — 2026-10-30

**Superseding result: [Solo movement now works](solo-movement.md).** The local
player moved +1 m in world X and +3 m forward through a temporary player-filtered
hook and native setter. The user confirmed movement and normal driving. All
direct-test hooks were removed. The older no-writes/no-movement statements below
describe the source-inspection phase, before these live tests.

**Step 2 of 5 remains incomplete, but there is now a directly compatible
movement-hook candidate.** Source inspection and read-only live byte checks
are complete. No source from Luna was executed, no hook installed, and no game
memory written. Moving our own car remains untested.

**Follow-up at 22:38 JST: player receiver identified.** A manually reconstructed
natural execution sample contains the hook function with RDI `0x5baa0c70`.
The validated current-car controller resolves owner `0x39db5660`, whose physics
interface is `0x5baa11e0`. Thus this player's hook receiver is precisely
`physics_interface - 0x570`. The hook must explicitly filter against the
current player; it is not inherently player-only. These addresses are valid
only for this process/session. See the detailed ownership proof below.

## Source and reproducibility

Repository: https://github.com/Shinayakae/forzaluna

Inspected commit: `d9d07739f08e90888a5be859638d045db46fc4e1`.
Main file: `src/Forza Horizon Luna Open Source.cs`, git blob
`d2ca5671fc30414d9753487d071b09e504e76700`, SHA-256
`297e10b800972b5131b11c8ffa3862d1c86b7733302a4856eebc31668a53d14f`.
Cached at `/home/alpaar/.cache/fh6-references/forzaluna/Luna.cs` with
`provenance.json`. Raw download used the main URL; the downloaded content's
git blob hash matched the file metadata at the pinned commit.

Pinned [main source](https://github.com/Shinayakae/forzaluna/blob/d9d07739f08e90888a5be859638d045db46fc4e1/src/Forza%20Horizon%20Luna%20Open%20Source.cs).

## Compatible hook and what it does

| Candidate | Pattern | Saved loaded-code matches | Live verification |
| --- | --- | --- | --- |
| VehicleControls | `F3 0F 10 4F 24 49 8B ? 0F 28 ? F3 0F 5C ? ? ? ? ? F3 0F 10` | One, RVA `0x031cf327` | All 22 bytes match |
| NoClipBypassPhysicsGetter | `48 8B 41 10 0F B6 80 A8 04 00 00 C3` | One, RVA `0x016c72d0` | All 12 bytes match |

Evidence: [snapshot scan](../recordings/forzaluna-signature-scan.json) and
[live checks](../recordings/forzaluna-live-signatures.json). Snapshot `.text`
starts at RVA `0x1000`; its hash is recorded. Live check used PID 95554,
validated start ticks 2954172, then `O_RDONLY`/`pread` at base `0x140000000`.
These are byte-compatibility checks, not proof a hook is safe to install.

`GetVehicleControlDescriptor` (lines 45696–45705) replaces five bytes:
`movss xmm1,[rdi+0x24]`. `BuildVehicleControlLayout` (45716 onward) captures
RDI into its own allocation. A pending teleport copies a 16-byte position
into `[rdi+0x50]`, zeros 16 bytes at `[rdi+0x20]`, and clears its pending byte.
The emitted body finishes by replaying the original instruction (46082).

The enclosing game function is RVA `0x031cea60`–`0x031cf46d` per `.pdata`.
At entry `0x031cea7f`, `mov rdi,rcx` establishes the captured object as the
function receiver. This does **not** establish it is exclusively the local
player: Luna's hook captures each receiver without an explicit owner filter.
Do not treat its name `ReadCurrentVehiclePointer` as proof of player identity.

Luna treats the layout as velocity `+0x20`, angular velocity `+0x30`, orientation
quaternion `+0x40`, position `+0x50`. **The orientation interpretation is wrong
for our receiver:** the verified game position getter reads receiver `+0x40`.
The game computes `+0x50` from that position plus a basis-transformed local
offset. Do not copy Luna's orientation-lock code or assume writing `+0x50`
alone updates the authoritative transform. See the position-layout proof below.

`QueueVehicleControlTeleport` (36787–36802) writes target data first, then
sets a pending byte in the custom detour allocation. The injected consumer
executes in the engine's natural call path. This is **not** the native
RestoreCarPosition/CarModule queue and does not require externally calling
that queue's unsafe append routine. Its host-side lock only serializes app
producers; it does not establish player ownership, object lifetime, multiple
game-thread safety, or safe code patch installation.

## Airbreak caveat

The active `SetNoClipRuntimeHook` path (30973–30993) installs vehicle capture
and camera hooks, then starts a 16 ms host timer. `ApplyNoClipToCurrentVehicle`
(33325–33465) reads WASD/camera direction, writes X/Z at `+0x50/+0x58`, zeros
horizontal velocity, and damps/locks orientation. That body does not move Y
and is not by itself full three-axis collision-free flight.

`BuildNoClipAsm` (45528–45566) separately defines a predicate replacement that
returns 1 when enabled, otherwise reads `[ [rcx+0x10] +0x4a8 ]`. The descriptor
matches our build, but the active profile NoClip branch (28378–28396) starts
the guard and returns before generic descriptor installation. Therefore do
**not** claim that Luna's active NoClip uses this predicate or that the
predicate's collision/physics semantics have been independently established.

## Recommended continuation

1. Ownership trace is complete for the observed session; retain an explicit
   engine-context comparison against the freshly resolved current player.
2. Review the minimal detour's register/flag preservation, concurrency, and
   installation/removal under Proton; retain the debugger-attachment stop.
3. Then implement a bounded local-player teleport prototype with explicit
   ownership/lifetime checks and restoration. Validate one small displacement
   before adding continuous movement or three-axis airbreak.

This can shorten the route to the first Solo position change by supplying a
matching hook and real field layout. It does not solve remote-car creation,
networking, or prove a reliable time-to-first-movement estimate.

## Player ownership proof and caller chain

Evidence: [receiver proof JSON](../recordings/forzaluna-player-receiver.json) and
[loaded-code disassembly](../recordings/forzaluna-receiver-disassembly.txt).
The current controller was re-resolved using the same subscription, callback,
handler and identity checks as `native_probe.c`; the owner and physics-interface
vtables matched `0x064a3d38` and `0x06c4b5f0` respectively.

The physics-interface vtable slot `+0x1798` points to `0x031cfd40`.
That function preserves its receiver in RBX and at `0x031cfe52` subtracts
`0x570` before calling `0x031dd590` at `0x031cfe59`.
The latter preserves its receiver in RBX, then passes it unchanged at
`0x031ddb13` into `0x031cea60` at `0x031ddb16`. The hook function establishes
RDI from RCX at `0x031cea7f`. This proves the interface-to-hook-object relation.
Another observed path enters `0x031dd590` through `0x0319e2f0` and its object
field `+0x18`; there is no local-player identity check in this handoff.

Existing CPU recording `user-cpu-frame-20261030-220514.jsonl`, zero-based
sample **9**, TID **95606**, sampled RIP `0x14313ac06`, RSP `0x16cfe690`.
Two-frame manual reconstruction, using decoded instructions rather than the
prototype metadata unwinder:

| Stack location relative to sampled RSP | Meaning | Captured value |
| --- | --- | --- |
| `+0x118` | Return from `0x0313aa10`: two pushes plus `sub rsp,0x108` | `0x1431692de` |
| `+0x130` | RDI saved by that function | `0x5baa0c70` |
| `+0x160` | RDI saved by parent `0x03169290`: three pushes plus `sub rsp,0x40` | `0x5baa0c70` |
| `+0x178` | Parent return to Luna hook's enclosing function | `0x1431cf403` |

At that caller PC the hook function still uses RDI as its receiver. Both
independent saved RDI slots agree, and match the current player's independently
resolved physics interface minus `0x570`. The source recording hash and exact
derivation are in the JSON. Twelve relevant loaded-code excerpts, including
prologues and interface adjustment, were rechecked against live memory and
matched. This establishes observed player ownership without relying on the
unvalidated general-purpose unwinder.

The prototype unwinder additionally reports other receivers `0xa02931c0` and
`0x9f302240` in the same physics-update function; those additional identities
are not independently reconstructed here. The generic interface/caller flow
already requires a player filter regardless of these additional samples.

A fresh 15-second read-only CPU capture is saved as
`forzaluna-receiver-cpu.jsonl` with log and prototype unwind JSON. It had
142 samples, zero lost, and **no matching receiver-route frames**. It adds no
positive ownership evidence; the manual proof above uses the earlier sample.
No profiler remains active.

## Correct position layout for this build

Let `P` be the owner field `+0x7740`, and `R = P - 0x570`.

| Field | Game-code evidence |
| --- | --- |
| `R+0x40` / `P-0x530` | Getter `0x0317d900` copies this 16-byte position. Setter `0x031d7280` stores the new vector here and updates related state. |
| `R+0x50` / `P-0x520` | Helper `0x03174fb0` computes `position40 + basis80 * offset150.x + basis90 * offset150.y + basisA0 * offset150.z`, then stores it here. |
| `R+0x80/+0x90/+0xa0` | Basis vectors used by that position refresh; consistent with the earlier three-vector orientation interface. |

The native setter calls `0x03174fb0` after writing `R+0x40`. At the live check,
`R+0x150` was zero, so the two positions matched. Their equality is not proof
they are interchangeable. Luna's `LockFlyVehicleFlat` writes four floats at
`R+0x40` as though it were a quaternion; copying that behavior would overwrite
the verified position vector. The four-component position's last value in the
live sample was about `-41.24`, whose semantics remain unknown; preserve it.

Next implementation should use the verified ownership relation and account
for both position vectors and native setter side effects. Register and flag
preservation, code-patch installation, removal, and car-switch lifetime remain
required before the first live movement test. No collision-free flight or
three-axis movement is proven by these read-only findings.
