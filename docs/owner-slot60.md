# Owner virtual slot +0x60 — 2026-10-30

Identified a named game action, **`ResetPlayerCarInPlace`**, that calls the
vehicle owner's virtual slot `+0x60`. That slot enters the state/reset path at
RVA `0x008f5170`, which reaches the previously identified movement helper.
No executing thread or safe update phase has been established. Step 2 of 5
remains incomplete; movement and spawning remain untested.

## Verified path

All addresses are RVAs in the recorded Steam build. The
[disassembly and metadata evidence](../recordings/owner-slot60-disassembly.txt)
records the image base, snapshot hash, instructions, and fresh metadata bytes.

| Entry | Evidence |
| --- | --- |
| `0x047c73a0` | Factory allocates a `0x128`-byte action and installs vtable `0x06f29608`. It initializes properties named `reset_ai`, `start_engine`, and `restore_bucket_id`. |
| `0x047cbaf0` | Returns/initializes the action's metadata descriptor at `0x0aae0d40`, with size `0x128`. Factory passes this descriptor and the action to its wrapper constructor. |
| Descriptor `+0x10` | Fresh read contains `base+0x06f297c0`, the string `ResetPlayerCarInPlace`. This identifies the action through its constructor/metadata chain, not merely a nearby string. |
| Action vtable `+0x20` → `0x047c2500` | Obtains a retained vehicle reference, prepares a small state descriptor, and invokes the vehicle's virtual slot `+0x60` at call site `0x047c25d1`. Releases the vehicle afterwards. |
| Owner vtable `0x064a3d38` `+0x60` → `0x008f5170` | Passes the owner and descriptor to `0x02ac3150`, followed by substantial vehicle-state resets. The latter can call `0x02abd8d0`. |

The owner constructor at `0x008e2ee0` installs vtable `0x064a3d38` at the
object's start. It separately installs another interface vtable at **object
offset** `+0x60`. This embedded interface and **virtual-method offset** `+0x60`
are distinct. The latter is the entry traced here.

## Vehicle lifetime and descriptor

The action obtains a candidate through `0x009597c0`, then uses `0x005ca740`
to acquire a retained vehicle reference. These helpers traverse vehicle-related
objects, apply eligibility checks, validate the reference/control object, and
retain the selected vehicle. The action skips its reset work if that result is
null and releases the retained vehicle through its virtual `+0x18` afterwards.
The exact meanings of the eligibility predicates remain unknown. A cached raw
owner address does not reproduce this lifetime handling.

At the slot call, `RCX` is that vehicle and `RDX` points to this initialized
12-byte stack descriptor:

| Descriptor offset | Value supplied by this action |
| --- | --- |
| `+0x00` (DWORD) | `0` |
| `+0x04` (byte) | Evaluated `reset_ai` property; factory default is false |
| `+0x05` through `+0x0b` (bytes) | All `1`; individual semantics unconfirmed |

The action's factory defaults `start_engine` to true and `restore_bucket_id`
to false. After the reset, it conditionally invokes owner virtual `+0x268`
when `start_engine` evaluates true. If `restore_bucket_id` evaluates true, it
passes the saved owner byte at `+0x9154` to owner virtual `+0x258`, with a true
third argument. These property names support those interpretations, but the
full semantics of those virtual methods remain unverified.

For descriptor DWORD `0`, `0x02ac3150` saves current physics position and
orientation, changes state via `0x02ac3490`, and calls `0x02abd8d0` with the
saved transform. That helper clears velocity-like vectors and performs other
simulation updates. This named action therefore provides evidence of an
in-place simulation reset. It does not supply a destination position for the
requested small relocation or prove continuous movement control.

## Dispatch/thread findings

`0x047c2500` is reached through the action object's virtual `+0x20`; no direct
`E8` calls to this entry were found. The action constructor and wrapper establish
an indirect action interface, but the engine loop that invokes that interface
has not been uniquely connected to this action. No queue, lock, thread ID, or
verified main/simulation-thread boundary was identified.

The action first calls `0x00b00950`. That helper sets `EDX=2` and tail-jumps to
`0x0042ea40`; the loaded code at the latter is simply `ret 0`. It provides no
thread validation or scheduling in the observed build. Its presence must not
be treated as permission to invoke the action from a remote thread.

The previously observed game TLS use in `0x008f5170` and `0x02ac3150` still
applies. Static TLS accesses do not identify the executing thread or establish
that an arbitrary thread has valid game context.

## Coverage and limits

Used the earlier read-only loaded `.text`/`.rdata` snapshots and the installed
Capstone library, decoding within PE runtime-function ranges. The scratch scan
checked itself on a known `call [rax+0x60]` encoding before scanning. It found
1,127 indirect call/jump candidates with displacement `+0x60`, plus two
RIP-relative references to the exact owner vtable, in constructor/destructor-like
paths. The candidates span unrelated interfaces: several calls through reference
control objects also use `+0x60`, and transform getters use the same offset on
other objects. Their receiver types and argument flow must be distinguished.
The scan does not cover every register-loaded function pointer or instruction
outside the runtime-function ranges.

Read the action metadata through `/proc/47058/mem` opened read-only to verify
its name pointer. No breakpoints, debugger attachment, game calls, or memory
writes were performed. The game remained present with `TracerPid: 0`.

The next required evidence is a natural execution stack/thread for this action
or its engine executor, plus the current vehicle state and update phase. The
patched debugger's successful fixture checks do not establish that it can safely
observe the host game across the existing namespace boundary.
