# Integrity callback audit — 2026-10-31, parked Solo session

**Superseding runtime result:** the periodic clean-window protocol has now
passed live idle and active diagnostics. The active run completed 180 seconds,
18 windows and 1,956 native updates, then survived 60 seconds after verified
cleanup. The keyboard controller is re-enabled, initially OFF. See the current
result in [airbreak-stability.md](airbreak-stability.md). The read-only evidence
below explains the protected callback, but its older disabled/no-fix statements
precede this live validation. Full internal termination semantics remain unknown.

The user confirmed Solo and parked. Read-only preflight found Linux PID
239913 / start ticks 6851889, Windows PID 376, owner `0x40a856d0`, receiver
`0x3feb0b90`, position `(-2020.800049, 134.277893, -3108.400146)`, and zero
velocity. The executable fingerprint, PE header and player chain passed the
existing preflight. No hook was installed, callback substituted or debugger
attached during this audit.

## Verified observations

1. Original hook bytes are `f3 0f 10 4f 24`; callback slot RVA `0x07175d30`
   contains `base + 0x053fda10`. Fresh checks still match both originals.
   Evidence: `recordings/move-preflight-20261030-234655-204100.log` and
   `recordings/integrity-code-validation-20261031.json`.
2. The callback's first 64 bytes differ across **the same process lifetime**.
   Startup at 08:43 JST begins `d5 94 42 b2 29 af`; at 08:47 JST it begins
   `d5 94 42 45 32 d1`; at 08:48 JST, `d5 94 42 8b 61 23`. The callback
   pointer remains original. These observations establish that a saved static
   byte dump is insufficient; they do not establish why those bytes change,
   what the callback returns, or why the previous game exited. Evidence:
   `recordings/startup-readonly-20261031-0843.json`,
   `recordings/integrity-vtable-readonly-20261031.json`, and the validation JSON.
3. Six surrounding function ranges match the old saved text exactly (3,680
   bytes total). The signature anchor at RVA `0x053e57f2` is inside the routine
   starting `0x053e57ec`. Vtable slot zero `0x053e5af8` calls that routine,
   tests deletion flags and conditionally frees the object. This supports a
   **destructor**, rather than constructor, interpretation for the anchor.
   A separate routine `0x053e5550` calls a base initializer and installs the
   same vtable. This corrects the earlier name; it does not invalidate the
   RIP-relative calculation of the slot. No direct references to the protected
   callback were found in the saved, decodable functions. The scanner does not
   cover all possible indirect/protected dispatches.
4. A 12-second user CPU capture on 12 currently active threads produced 3,428
   samples and zero lost records. No sampled instruction pointer was directly
   inside the callback range from historical pdata. This does **not** prove
   the callback is inactive: selection can miss a low-CPU thread, and protected
   dispatch may run elsewhere. No prototype stack unwind was used. Evidence:
   `recordings/integrity-cpu-baseline-20261031-summary.json`, matching log and
   metadata. Raw registers/stacks remain in the local JSONL recording.

## Baseline result

The read-only Windows exit monitor completed **180,019 ms** with the game
alive. The monitor has exited; no sampler or hook helper remains. Evidence:
`recordings/airbreak-watch-20261030-234654-349098.log` (`exit=0`). This proves
survival over this observation window, not compatibility with any hook.

## Natural callback invocation established — follow-up after stable driving

The user drove normally and confirmed stability. Further read-only work found
one object with this class's vtable at `0x010217f0`, in the resident writable
maps searched below `0x500000000`. The scan was bounded to 20 seconds / 2 GiB
and read only pages reported resident. Its `+0x10` field is `base+0x053a56c0`
and `+0x18` is `2`. A reference was found in a node at `0x01028210` and two
references in the Windows stack mapping `0x0f0f2000–0x0f1f0000`. These are
observed addresses, not a proven node-layout or lifetime contract. Evidence:
`recordings/integrity-object-scan-20261031.json` and
`recordings/integrity-object-references-20261031.json`.

The earlier CPU capture identifies TID **239977** using this stack. Manual
single-frame recovery in native code, with independently checked prologues,
found a return into Wine `ntdll.dll` from routine RVA `0x053d9270`. The routine
keeps its incoming argument in R14 and reads the two-pointer exception/context
layout. The saved-stack decoder now follows those pointers only inside each
sample's captured stack and verifies IP/register agreement plus
`RBP == RSP+0x100`. Windows structure offsets were compile-checked against the
installed Wine headers. This avoids relying on the unvalidated generic unwinder.

The **30-second capture of TID 239977** completed with **2,244 samples, zero
lost**. Of these, 214 contain decodable saved exception contexts, all code
`0xc000001d`. These are sampled handler states, not 214 distinct exceptions.
Record **line 148** establishes the actual callback invocation:

| Saved field | Value |
| --- | --- |
| Exception address / saved RIP | `base+0x053fda10`, exactly the original callback entry |
| Saved RCX and RSI | `0x010217f0`, matching the live object |
| Saved RSP | `0x0f1ef528` |
| Qword at saved RSP | `base+0x053c366e` |
| Sampled handler PC | `base+0x053da139` |

The qword at the entry stack pointer is a concrete **caller-return lead** under
the normal x64 call convention. It lies in a second protected routine whose
historical range is `0x053c0ef8–0x053c8e97`; its bytes do not support ordinary
static disassembly. It is not yet a decoded dispatch instruction or proof of
how the caller consumes return values. The saved entry context does prove
natural invocation of the expected original callback with the expected object.
Evidence: `recordings/integrity-natural-callback-proof-20261031.json`,
`recordings/integrity-worker-contexts-20261031.json`, and the matching CPU log.
The raw stack/register data remains local in the JSONL capture.

The first capture also contains 72 handled illegal-instruction contexts across
its selected threads. The game survived both captures and the user reports
normal driving. Consequently **illegal-instruction log counts alone cannot
diagnose the earlier crash**. This does not establish that all such exceptions
are harmless or that a future unhandled exception would be harmless.

The fresh final checks still show original hook instructions and original
callback pointer. No live hook, callback substitution, debugger attachment,
launch-setting change or game restart was performed. No profiler remains.

## Consequence for the next diagnostic

No new stability fix is established. After three failed live approaches, do
not interpret a healthy baseline as permission to repeat the persistent hook.
The doubtful assumption is that replacing this protected virtual method with
an immediate return preserves everything its caller and surrounding integrity
machinery require. An exact caller/return/side-effect contract remains missing;
timing differences alone do not establish it. The prepared periodic-window
candidate is still untested, and default live activation remains disabled.

The next analysis should follow the now-established protected caller at
`0x053c366e` and determine its required state transitions around callback entry
and return. A static scan of directly encoded virtual `+0x30` calls did not
find this protected path. Do not re-run the broad scans merely because they
produced other candidates. Alternatively prepare a materially different design
using the previously verified short-lived movement path, reviewing its costs
and limits before any live trial.
