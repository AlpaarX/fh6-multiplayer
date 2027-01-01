# Deferred movement: post-physics dispatch

The deferred movement consumer is the registered **`CarModule::PostPhysicsUpdate`**
method. Its normal static route runs synchronously inside the simulation frame
update, through `KnownEventMap::CallPostPhysicsUpdate`. This establishes a named
engine phase and a concrete dispatcher, extending the earlier queue-only trace.

**Step 2 of 5 remains incomplete:** the active execution thread, external
synchronization contract, and safe invocation point have not been observed.
Movement and spawning remain untested. No game attachment, process-memory read,
write, or game-function call was performed during this follow-up.

## Build and evidence

The [preserved disassembly](../recordings/post-physics-dispatch-disassembly.txt)
contains snapshot hashes, decoded strings, pointers, event keys, registration
code, and dispatch instructions. All addresses here are RVAs; the recorded
image base is `0x140000000`.

The on-disk executable SHA-256 was rechecked as
`b8c18ec88ab3143da03c3bb9bd9d0761f23e00f809b1bd9d50cf07496e5d1ce5`.
Instruction analysis uses the earlier loaded `.text` snapshot, whose SHA-256 is
`73e28f90ca2670a52cc21f6d124b672119d5475f47999afc519c1a7858772ed5`.
On-disk bytes were used only for PE imports and static event keys within the
file-backed `.data` section, not as substitutes for loaded instructions.
Disassembly windows were checked against instruction boundaries in their
containing unwind ranges. Small leaf thunks were inspected separately because
they can lack unwind entries. The snapshot remains non-atomic and historical.

## Consumer identity and registration

| Link | Verified evidence |
| --- | --- |
| Type name | `0x00101300` registers the string `CarModule` at `0x0694c8a8` with descriptor accessor `0x008a84c0`. |
| Queue owner | Constructor `0x01a612f0` installs primary vtable `0x0694ee88`. Its metadata slot `+0x08` is `0x01a6afd0`, which jumps to that same descriptor accessor. The factory allocates `0x220` bytes. |
| Named method | Registration `0x01a62b20` stores thunk `0x00633b00` at `0x01a630d4` and supplies the string `PostPhysicsUpdate` at `0x064426e8` to the method descriptor constructor. The receiver adjustment is zero. |
| Invocation | Registered callable slot `+0x10` is `0x00431190`: it adds the stored adjustment to the supplied receiver, loads a float argument into `XMM1`, and tail-calls the stored thunk. Thunk `0x00633b00` jumps through that receiver's primary vtable `+0x38`. |
| Consumer | The saved pointer at `0x0694eec0` is `base+0x01a6c6e0`, the callback-queue drain already traced to the movement helper. The consumer does not use the float argument. |

This identifies the receiver and method through metadata and instructions.
A shared virtual-slot offset alone would not establish this connection.

## How the dispatcher includes this method

The module-registration loop at `0x04023400` processes retained module entries.
At `0x0402354c` it calls `0x0407b820` to calculate known-event flags, then passes
the **same module pointer** and those flags to `0x040758a0` at `0x0402355b`.
The destination map is loaded from the module root at `+0x160`.

Flag calculation queries the module's metadata, including the key reached
through global `0x08fb2e10`; a successful query sets bit 5 (`0x20`) at
`0x0407b909`. On-disk static data at `0x08fb2e10` points to `0x08fb2de0`, whose
value is `0x8919f0b03b710e45`. Independently computing FNV-1a-64 of
`PostPhysicsUpdate` gives exactly that value. The corresponding pre-physics
key is `0x25fa5232046b560e` at `0x08fb2dd8`.

Insertion `0x040758a0` tests bit `0x20` at `0x04075998` and appends the module
pointer to the map's vector at `+0x78`. It then passes the event-mask byte to
module virtual `+0x60`. For this module, that method is `0x0404cc80`, which
stores the byte at module `+0xbc`; virtual `+0x58` reads it. These accessors
therefore handle the event mask on this registration route, not an identified
thread-affinity or locking flag.

Dispatcher `0x04077530` references the UTF-16 profiling name
`KnownEventMap::CallPostPhysicsUpdate` at `0x06e192d0`. It copies the map's
`+0x78` vector through `0x00509630`, iterates the copied pointers, establishes
a TLS scope through `0x032cfa90`, and invokes primary virtual `+0x38` at
`0x04077623`. It restores the TLS scope through `0x032cfd20` after each call.
The module root's `0x04026220` calls this dispatcher for its `+0x160` map,
then its `+0x158` map.

This is a concrete registration/dispatch route. It does not observe whether a
particular live `CarModule` instance is currently registered in either map.
Copying the module-pointer list also does not synchronize the callback queue
inside a module or prove the pointed-to objects remain alive independently.

## Connection to the frame update

The following calls stay on their caller's thread; none of these dispatch
edges creates a thread or submits the consumer to a worker:

| Stage | Static connection |
| --- | --- |
| Application | Constructor `0x00eab7e0` installs vtable `0x06572530`. The frame route at `0x02a7e090` calls application virtual `+0x110` at `0x02a7e268`; this vtable entry is `0x00eca570`. |
| Game manager | Application `0x00eca570` uses its `+0x1d0` receiver for virtual `+0x70` at `0x00ecb7e3`. The saved base and Forza game-manager vtables both resolve that slot to `0x02a84030`, named `GameManager::Update` by its profiling string. |
| Simulation | `GameManager::Update` takes its simulation receiver from `+0x20`, loads primary virtual `+0xc8` at `0x02a84653`, and calls it at `0x02a846d1`. Forza simulation vtable `0x064b0cf0` resolves that slot to `0x0096eb40`, whose profiling string is `ForzaSimulation::Update`. This calls base `Simulation::Update`, `0x029c4e60`, at `0x0096f1d4`. |
| Post-physics hook | `Simulation::Update` preserves its receiver in `R14` and calls its virtual `+0x108` at `0x029c610b`. The same Forza vtable resolves it to `0x00967c40`. That hook calls the base simulation post-physics operation first, then invokes the entity-model wrapper at `0x00967d03`. |
| Module dispatch | Wrapper `0x0215c260` establishes TLS tag `0xc02`, calls the module root's `0x04026220`, then restores TLS. The root reaches `KnownEventMap::CallPostPhysicsUpdate`, whose registered module call can resolve to the queue consumer. |

These virtual resolutions describe the route for the corresponding constructed
types. The current application/game-manager/simulation receivers and module
membership were not sampled; this is not a recorded live stack.

The outer loop itself is concrete: startup `0x0042cac0` constructs the
application, stores it at global `0x0a82a8c0`, and calls loop `0x02a7df60`.
That loop can call frame routine `0x02a7e090` at `0x02a7e049`.

There is also a conditional path in that loop: it tests the result of
`0x0298bdf0` and application byte `+0x338`; when both tests select the other
branch, it updates a referenced control object, calls `0x0298e000`, and
reaches `0x035457c0` instead of calling the frame routine at that site.
The branch's full scheduling semantics and runtime selection are unproven.
The direct loop route alone cannot establish that the live consumer executes
on the startup thread.

## Thread and synchronization boundary

The evidence supports **synchronous execution in the simulation post-physics
dispatch context**. It does not identify a live Windows thread ID, a Linux TID,
the active outer-loop branch, lock ownership, or the producer's permitted
execution context.

The consumer and append bodies use ordinary queue-field updates. No explicit
queue lock or atomic queue-count operation was identified in them. The
dispatcher's copied module list, TLS tags, and reference-count atomics do not
make external concurrent append safe. The timing helper `0x03546e30` near
the outer application call reaches PE import `QueryPerformanceCounter`; its
presence must not be described as lock acquisition.

One further static boundary is explicit: application initialization slot
`+0xf0` points to `0x02a79b90`, but its bytes in the saved loaded snapshot do
not decode as a coherent implementation. The preserved undecodable bytes
cannot establish how it initializes the loop's scheduling state. No attempted
decryption or substituted on-disk instruction sequence was used.

The remaining prerequisite is a reliable observation of this specific route's
executing thread, receiver lifetime, and synchronization/update state during
natural game execution. Both earlier live debugger workflows failed game
stability, so [further attachments remain stopped](observer-detach.md).
This static result supplies precise observation targets; it does not authorize
remote invocation or complete the movement-control gate.

At the final availability check, `pgrep -a -f '[f]orzahorizon6[.]exe'` returned
exit code `1` with no matches. There was no matching running process from which
to refresh the missing initialization code through the previously validated
read-only method. No game launch was attempted.
