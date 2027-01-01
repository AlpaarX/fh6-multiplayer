# Movement caller inspection — 2026-10-30

Step 2 of 5 remains incomplete. The calling convention, vehicle-state
dependencies, and static **post-physics dispatch phase** are identified. The
executing thread, synchronization contract, and safe invocation point remain
unproven. Movement, physics consistency after movement, and second-car
creation/removal have not been tested.

Latest blocker: the [game exited unexpectedly after observation](observer-detach.md).
The repaired debugger passes the extended fixture regression but also failed
the subsequent game stability check. Further attachments remain stopped.

Follow-up: [owner-slot inspection](owner-slot60.md) connects virtual `+0x60`
to the named `ResetPlayerCarInPlace` action. It supplies a state descriptor and
resets the current pose; the engine executor's thread remains unidentified.

Latest static result: [the post-physics dispatch trace](post-physics-dispatch.md)
identifies the queue owner as `CarModule`, connects its registered
`PostPhysicsUpdate` method to `KnownEventMap::CallPostPhysicsUpdate`, and traces
the engine route through `Simulation::Update`. The outer loop has a conditional
scheduling path; neither its runtime selection nor an active thread ID is
established. Its initialization method is undecodable in the saved snapshot.

## Evidence and method

Read the running process through `/proc/47058/mem` opened read-only, without
attaching a debugger, setting breakpoints, writing game memory, or calling game
functions. Verified the executable SHA-256 against the recorded baseline and
checked the loaded PE timestamp and image size. The observed image base was
`0x140000000`; all addresses below are RVAs, unless stated otherwise.

The on-disk candidate function bodies differ from their loaded code and do not
decode as the observed movement functions. Caller analysis therefore used a
read-only snapshot of loaded `.text`, not the on-disk instruction bytes.
The snapshot was not atomic; it cannot establish runtime ordering or lifetime.

Scanned the loaded `.text` for direct `E8 rel32` calls and `E9 rel32` jumps,
then decoded containing PE `.pdata` ranges to verify instruction boundaries.
Confirmed **23 distinct direct call sites** to `0x02abd4f0`, **22** to
`0x02abd8d0`, and **one** to `0x031d7280`; no direct `E9` references to these
entries were found. This is not an exhaustive indirect-call analysis.
Some `.pdata` entries are function fragments: `0x02abd8d0` continues beyond
its first entry's end at `0x02abd90f` and returns at `0x02abdab0`.

Decoded callers, upstream paths, orientation accessors, and the TLS helper are
preserved in [the disassembly](../recordings/movement-callers-disassembly.txt).
Its header records build and snapshot hashes. The temporary raw snapshot is
`/tmp/fh6-callers-text.bin`; it is not a persistent project dependency.

## Arguments and vehicle state

Observed argument layout for `0x02abd4f0` and `0x02abd8d0`:

| Register | Observed requirement |
| --- | --- |
| `RCX` | Live vehicle owner, with a valid physics interface at owner `+0x7740`; these paths dereference it without a null check. |
| `RDX` | Readable 16-byte position vector. The higher-level wrapper uses `movaps`, requiring 16-byte alignment. The fourth component's meaning is unconfirmed. |
| `R8` | Readable, 16-byte-aligned **48-byte orientation basis**, containing three 16-byte vectors. Axis order and handedness remain uncalibrated. |

The 48-byte requirement is directly supported by physics vtable `0x06c4b5f0`:
slot `+0x5f8` resolves to getter `0x0317d880`, which copies three vectors;
slot `+0x600` resolves to setter `0x031d7110`, which reads three aligned vectors.
A single vector or Euler-angle triple is insufficient for this argument.

The higher-level wrapper `0x02abd4f0` performs setup only if owner `+0x9078`
is zero and the DWORD at `+0x78e8` is not `7`. These checks **skip setup, not
movement**: both branches reach `0x02abd8d0`. When setup runs, it conditionally
handles the object/control-block pair at `+0x7868/+0x7870`, calls
`0x0297e7d0` on owner `+0x77c8`, sets `+0x9078` to `1`, calls physics slot
`+0x1390` with true, calls owner slot `+0x320`, and writes float `1` at `+0x9074`.
After movement it tail-calls `0x029ad680` using owner `+0x9050`.
The semantic state names and reset/completion conditions are not established.
These fields must not be set manually to imitate an assumed state.

The lower helper applies position through physics `+0xf70`, orientation through
`+0x600`, clears two vectors through `+0x5a8/+0x5d8`, and calls additional
simulation methods. It can also perform a world-query-like virtual call through
owner `+0x60`, depending on the requested height and available interfaces.
This is synchronous mutation of related simulation state, not an identified
thread-safe enqueue operation. Clearing velocity-like vectors also means a
successful relocation would not by itself prove continuous multiplayer motion.

## Concrete caller paths

| Caller path | What the instructions establish |
| --- | --- |
| `0x0479d2d0` → call `0x0479d3d7` → `0x02abd4f0` | Validates/clears a vehicle handle through its control object, requires a non-null vehicle, converts orientation through `0x037b1360`, then selects among three movement variants. Input mode `0` selects the high wrapper, `1` selects `0x02abd8d0`, and `2` selects `0x02abd730`. Other mode values follow the high-wrapper branch. It rechecks the handle and sets owner `+0x9079` afterwards. Mode names are unknown. |
| `0x0483f110` or `0x0483f320` → `0x048b07d0` → call `0x048b082c` → `0x02abd4f0` | Uses a retained vehicle reference, reads its current position and three-vector orientation, calls the high wrapper, then releases the reference. This provides a concrete argument/lifetime example, not proof of an available dispatcher. |
| Owner vtable `0x064a3d38` slot `+0x60` → `0x008f5170` → `0x02ac3150` | Loaded vtable entry at `0x064a3d98` contains `base+0x008f5170`. The caller passes the vehicle and a state descriptor into `0x02ac3150`, then resets other vehicle state. |
| `0x02ac3150` → `0x02ac3490` → movement branch | Saves current physics position/orientation, changes state using the descriptor, then selects movement: descriptor DWORD `1` invokes `0x02ac3e10` (which calls the high wrapper using stored transform data); values `0` and `2` invoke `0x02abd8d0` using the saved transform. Other values skip these movement branches. |
| Physics fragment `0x03181652` → call `0x031817da` → `0x031d7280` | Computes a position adjustment using the existing basis and calls the low-level position setter amid many related physics updates. Its enclosing operation and executing thread are unidentified. |

Additional wrappers at `0x02abd320` and `0x02abd890` unpack a combined
transform through `0x037b8700` before calling the high and lower movement
helpers respectively. These reinforce the position-plus-basis argument layout.

## Thread requirement: unresolved

### Deferred caller: RestoreCarPosition

The [frame-delay evidence](../recordings/frame-delay-disassembly.txt) identifies
an actual deferred execution route to movement. Factory `0x047c8050` creates
an `0xa8`-byte action with vtable `0x06f2a610`; metadata accessor `0x047cbbf0`
returns descriptor `0x0aae0cd0`. A fresh read-only query of the matching build
verified its name pointer: RVA `0x06f2ad88`, **`RestoreCarPosition`**.

Its virtual `+0x20` method, `0x047c4770`, evaluates a property named
**`frame_delay`** at action `+0x68`, default false at `+0xa0`:

| Path | Verified instructions |
| --- | --- |
| False | Calls helper `0x047cbd70` directly at `0x047c4947`. That helper obtains the current player vehicle, checks related state, and can call movement `0x02abd8d0` at `0x047cc02e`. Its complete state semantics remain unverified. |
| True | Acquires a referenced manager through `0x0141e4a0` / `0x01a686b0`, constructs a callback with vtable `0x06f2b000`, and passes it to `0x01a6d790` at `0x047c48e6`. Callback slot `+0x10` is thunk `0x047c5d30`, which jumps to `0x047cbd70`. |
| Append `0x01a6d790` | Adds a callback to the manager's queue at `+0x190`. Allocates/grows storage as needed, copies/moves the callable through `0x004eaf20`, and increments the queue count at manager `+0x1b0`. No explicit lock or atomic queue-count update is visible in this routine. |
| Consumer `0x01a6c6e0` | Uses the same queue layout, invokes each callable through `+0x10` at `0x01a6c738`, destroys it through `+0x20`, decrements the count, and advances/resets the head. Constructor instructions install manager vtable `0x0694ee88`; its slot `+0x38` points to this consumer. |

This establishes a copied callback and its consumer, rather than merely finding
a virtual call with a common offset. It does **not** prove the queue is safe
to append from another thread. The manager/control-object lifetime checks and
the caller's own execution context still apply. The later
[dispatch trace](post-physics-dispatch.md) identifies the static
`PostPhysicsUpdate` phase. Its executing thread is not observed, and the
property name does not establish a next-frame boundary.
Do not invoke the append function remotely or modify its queue directly.

No direct `E8` call candidates to the consumer were found in the saved snapshot;
its vtable entry provides an indirect route. The subsequent
[registration/dispatch inspection](post-physics-dispatch.md) connects that slot
to the named engine phase. This earlier inspection used saved code plus narrow read-only
metadata reads; no game debugger attachment, writes, or function calls occurred.

### Saved queue-consumer follow-up

The [additional disassembly](../recordings/queue-consumer-disassembly.txt) was
generated entirely from the saved snapshots, without accessing a running game.
It records snapshot hashes and preserves the factory, constructor, base
initialization, append, and consumer bodies together.

Factory `0x01a59f10` allocates `0x220` bytes and calls constructor
`0x01a612f0` at `0x01a59f32`. The constructor calls shared base initializer
`0x040478a0`, installs primary vtable `0x0694ee88`, and initializes the queue
at object `+0x190`. The saved `.rdata` independently contains consumer
`base+0x01a6c6e0` at vtable `+0x38`. The additional vtable installed at
**object offset** `+0x38` is a different interface; it must not be confused
with primary **virtual slot** `+0x38`. Construction alone does not establish
registration with an update dispatcher or its execution context.

The consumer is a drain-until-empty loop, not a captured batch:

| Instruction RVA | Observation |
| --- | --- |
| `0x01a6c6e6` | Tests the current count at object `+0x1b0`. |
| `0x01a6c710`–`0x01a6c738` | Resolves the current head and calls its callback. A null callable takes the failure path at `0x01a6c79a`. |
| `0x01a6c73b`–`0x01a6c76c` | Reloads queue storage/head after the callback, destroys the current callable, and clears its pointer. |
| `0x01a6c770`–`0x01a6c788` | Decrements the current count; if nonzero, advances the head and loops. Otherwise resets the head. |

No initial item count is saved. If a callback appends to this same queue and
returns normally with a valid queue, the added work can be reached in this
drain. That is a control-flow inference, **not proof that reentrant append is
supported**. Neither the consumer nor append body establishes a guaranteed
one-frame delay. The dispatcher may impose timing outside these bodies.

The consumer's count/head writes, like append's count update, use ordinary
memory instructions. No explicit lock acquisition or atomic queue-field
operation is visible in these two bodies. Atomic reference-count operations
in the action establish lifetime handling, not queue synchronization. An
external lock or single-thread execution remains possible and unproven.

The later [post-physics inspection](post-physics-dispatch.md) connects this
constructed manager to its named method and the engine's registration/dispatch
mechanism. Step 2 of 5 remains incomplete because runtime thread and
synchronization requirements are still unproven. Movement and spawning remain
untested.

### Additional named caller: StopCar

Follow-up static inspection identifies the `0x0483f110` and `0x0483f320`
callers as methods of **`StopCar`**, rather than destination-movement commands.
The [factory, metadata, vtable, and disassembly evidence](../recordings/stop-car-disassembly.txt)
connects these entries:

| Entry | Evidence |
| --- | --- |
| Factory `0x0486fe60` | Allocates `0x128` bytes and installs vtable `0x06f4ecb0`. Initializes a property named `duration` at object `+0x68`, with default float zero at `+0xa0`. |
| Metadata accessor `0x048b0340` | Returns descriptor `0x0aae6c78`, with size `0x128`. Factory supplies it to the action wrapper. |
| Descriptor `+0x10` | Fresh read-only metadata in the relaunched process points to RVA `0x06f501e0`, string `StopCar`. Executable hash and loaded PE timestamp matched the recorded build. |
| Vtable `+0x20` / `+0x30` | Resolve to `0x0483f110` / `0x0483f320`. Both can call helper `0x048b07d0`, at `0x0483f22f` / `0x0483f69c` respectively. |
| Helper `0x048b07d0` | Reads the retained vehicle's current position and full orientation basis, calls `0x02abd4f0` at `0x048b082c`, then releases that reference. |

The `+0x20` method obtains the player vehicle through `0x009597c0` and
`0x005ca740`, then dereferences it before any null check on that path. A live,
eligible player vehicle is therefore required; being in a process or menu is
insufficient. With zero duration, it invokes the current-pose helper immediately.
The `+0x30` method reads a clock-like value, updates stored duration and vector
state, and eventually invokes the same helper. Its full state semantics remain
unverified. These methods provide an additional explanation for why a movement
helper also clears velocity-like state. They do not establish a safe relocation
API or an executing simulation thread.

Both methods are indirect virtual entries; the earlier search restricted to
slot `+0x20` cannot cover the whole execution path. A subsequent scan for
functions calling slots `+0x10`, `+0x20`, and `+0x30` produced many unrelated
interfaces and did not uniquely identify the engine executor. No thread claim
is made from those offsets alone. This inspection used saved snapshots and one
fresh read-only metadata query, without a debugger attachment or game calls.

No executing thread ID, job phase, lock ownership, or reentrancy contract was
observed. Calling these entries from an arbitrary remote thread remains unsafe.

The state path at `0x02ac3150` surrounds its work with `0x032cfa90` and
`0x032cfd20`. Inspection of `0x032cfa90` shows access to `gs:[0x58]`, TLS index
RVA `0x0abd5e40`, and a saved/updated WORD at TLS-block offset `+0xa8`.
It has thousands of direct callers. This establishes dependence on game TLS
for that upstream route; it does **not** establish a simulation-thread check,
a lock, a queue, or that copying TLS would make remote invocation safe.

The necessary next observation is the executing thread and stack when the game
naturally reaches one of these movement callers, together with vehicle state
and update phase. A verified interrupt-and-detach workflow is needed first.

## Fixture recheck: failed

Latest status: the [patched isolated build](proton-source.md) has since passed
the fixture's watchpoint, timed-interrupt, explicit-detach, and completion checks.
The observations below describe the earlier installed-debugger failure.

Follow-up: [the crash diagnosis](winedbg-crash.md) confirms a null-context
dereference while removing a watchpoint after an attach-helper thread exits.
The detailed trace shows the handled exception was forwarded successfully;
the earlier failure-stage description below was based on the shorter log.

Rebuilt/checked the existing `debug_fixture.exe` target and reran
`check_winedbg_proxy.py` in its loopback-only user/network namespace, using only
the isolated `/tmp/fh6-native-probe-tests` prefix. The fixture reported Windows
PID `224`, worker thread `232`; WineDbg offered proxy port `42401`.

During the requested handled exception, WineDbg reported
`Internal crash at 000000014001E262`. GDB then reported
`PROXY_WATCH_FAIL Remote connection closed`; its detach command failed because
the remote target was no longer available. No successful completion-after-detach
was observed. The internal crash's root cause is unknown; this run does not
validate bounded interruption, worker coverage, or reliable detach.

The failure is appended to [the fixture log](../recordings/winedbg-proxy-test.log).
Earlier passing runs remain evidence of those runs only. No fixture or WineDbg
process remained after the runner's fixture-only cleanup; the game remained
present with `TracerPid: 0`. Do not transfer the fixture's terminate-on-failure
cleanup to the game. Live movement and spawning were not attempted.
