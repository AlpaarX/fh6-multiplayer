# Shared-world native prerequisites

Shared NPC traffic, synchronized destruction, and higher player capacity remain
**unimplemented**. Existing AI blocking and remote-car creation do not establish
those features. This investigation made no native calls, game input, or game-state
writes. It used saved code/captures; a separate validated read-only code capture
confirmed the four fracture functions below in the currently running supported
game.

## Correct local ancestry evidence

```sh
python3 tools/decode_world_effects.py /path/to/world-capture.jsonl --output /path/to/new-local-events.jsonl
```

The forensic decoder previously cached intact parents forever by placement bytes,
treated removal records as fresh parents, and deduplicated all later generations
using the same bytes. That could attribute later debris to retired owners or
suppress a later legitimate generation. Baseline debris could also be mistaken
for a newly observed fracture.

The decoder now tracks currently observed local owners, retires them on removal,
replacement and non-parent states, and clears eligibility across unavailable
samples/new baselines. Multiple live parents sharing placement bytes are ambiguous
and refused. Deduplication belongs to the current local generation; the original
intact pose is retained. Old `before` samples cannot revive retired owners.
New output files are exclusive and POSIX mode 0600.

Eight synthetic regression tests cover these rules and input/output preservation:

```sh
python3 -m unittest tests.test_world_ancestry -v
```

Reanalysis of the preserved `diagnostics/world-sync/fence-capture-20261104.jsonl`
produces **10 conservative local ancestry matches**, 30 unmatched child additions,
and zero ambiguous live matches. The earlier 14-event decoded file is preserved
as historical inference. The new count does not claim that only ten physical
fractures occurred: the capture cannot establish an eligible parent generation
for every observed child. Neither count establishes a cross-PC identifier.

Output `source_generation` is a decoder-local ordinal. `source_slot`, native
placement bytes, resources, positions and pointers are not established network
identities. Never replay them as handles on another PC.

## Verified fracture code, not a callable replay API

The saved runtime snapshot's `.text`/`.pdata` hashes were verified before extracting
function bounds and call candidates. Disassembly established the two direct
fracture calls. A fixed named code-only live capture subsequently matched all four
function hashes exactly, without reading heap objects, profile values or IAT data.

| Function RVA / bytes | Verified code fact | Remaining limit |
| --- | --- | --- |
| `a99460` / 4065 | Constructs debris state 5; copies source placement `+30/+38` to child `+a8/+b0`; handles original states 0/4 | This is an internal fracture operation with manager/resource/notification dependencies, not an approved arbitrary break call |
| `aa93c0` / 3292 | Call `aa9da6` iterates a collected native object-pointer list and passes manager/object to `a99460` | The collection's ownership, scheduling, and external request route must be established |
| `aac1a0` / 1455 | Call `aac36c` consumes a manager `+e158` batch through a native interface; validates local slot/occupancy, object `+150` owner match and `+160 == 0` | Queue producer, lease/generation lifetime and safe request submission remain unverified |
| `aa43c0` / 937 | Clears native membership and may issue queued notifications | Removal/repair is not destruction replay; calling this directly could omit collision and fracture bookkeeping |

The queued caller accepts local slot indices below `0x1200` and checks the manager
occupancy bitset before obtaining an object from `manager+390`. This is evidence
that lifetime validation is required. It does not make a slot stable across
streaming or machines. The ancestry fields currently lack a proven persistent
asset/placement identity and cross-PC resolution contract.

An additional current-game CODE capture matches the saved simulation wrapper
`973820` (12 bytes) and update wrapper `aa8890` (1242 bytes). The first loads
`simulation+378` and tail-calls `aac1a0`; the saved simulation vtable assigns it
slot `+268`. Static profiling strings identify `CWorldCollObjMan::UpdateObjects`,
`SmashObjects`, `StateChanging`, and `UpdateSoftBodies`. This narrows the correct
native consumer route; it does not prove that a CarModule callback may submit
world changes on its behalf.

The saved static interface path is `a9b8b0 -> 314f640 -> 314bef0`. It installs a
shared interface at manager `+e158/+e160`; constructor code names vtable `6c4d758`.
Getter `3150990` retains a shared result batch from inner state `+148/+150`.
Input method `31538e0` locks inner state `+c8` and copies **192-byte** input records;
it is not established as a request taking a prop ID. These additional interface
details come from saved code, separate from the six live-matched functions above.

## Complete static function fragments

The pure-byte helper `tools/native_unwind.py` groups registered AMD64 version-1
unwind fragments. Windows permits chained `RUNTIME_FUNCTION` entries, with an
even-padded unwind-code array before each chained parent record. Chaining can
continue through another chained entry. The helper follows those rules, rejects
cycles/unknown parents/unsupported formats, and preserves gaps instead of
inventing one continuous function span. It does not execute a stack unwind or
validate a callable native ABI. See [Microsoft's x64 unwind documentation](https://learn.microsoft.com/en-us/cpp/build/exception-handling-x64).

```sh
python3 -m unittest tests.test_native_unwind tests.test_world_ancestry -v
```

Fourteen tests pass. The helper establishes that state-refresh routine `3158110`
has six adjacent unwind fragments covering `3158110..31582aa`; its first entry
alone ends at `3158134`, before later branches. The four fracture ranges in the
table above each have one registered fragment and need no expansion. The missing
`.pdata` entry for leaf wrapper `973820` is not replaced with a guessed extent;
its explicit 12-byte instruction sequence was independently captured instead.

## Traffic and capacity boundaries

The existing `traffic_source` code enumerates a bounded retained simulation-car
list, checks owner/type/slot and retains an object only while copying its native
descriptor. The normal remote path builds and unloads its own no-driver actor.
Those operations do not identify authoritative live NPCs across clients or prove
that arbitrary additional remote actors fit the native allocator.

The client currently has one `net.remote`, one remote stream, one pose buffer and
one active remote-car lifecycle. Reliable auxiliary state, customization, maps,
UI and presentation likewise bind to that single remote. Raising the server
capacity constant would not implement more players.

| Required next evidence | Why it blocks enablement |
| --- | --- |
| Same untouched prop captured on two PCs and across unload/reload | Establish which asset/placement fields survive streaming and map to the same physical prop; reject collisions and ambiguous matches |
| Verified break request producer and owner/thread/lease contract | Reuse the legitimate native queue and native bookkeeping instead of writing occupancy bits or invoking a removal routine |
| Traffic ownership and per-entity native lifecycle | Define simulation owner, generation-bound server IDs, interest, handover, late join and safe create/remove on every receiver |
| Multiple remote contexts and measured native/resource limits | Every peer/entity needs independent transport state, native ownership, models, UI, maps, presentation and cleanup |
| User-operated two-PC native acceptance | Confirm collision/destruction agreement, streaming, late join, packet faults and post-cleanup survival |

The [gameplay release scope](gameplay-release-scope.md) defines the dependent
features. Current implementation must keep them unavailable until these contracts
and native behavior are verified.

Next action — 1 minute: run the ancestry regression test before interpreting a
new world capture; keep its outputs local and separate from network messages.
