# WineDbg crash diagnosis — 2026-10-30

The crash at `0x14001e262` is a confirmed null thread-context dereference in
hardware-watchpoint cleanup. Step 2 of 5 remains incomplete overall. A subsequent
[isolated build from matching Proton source](proton-source.md) passed fixture
watchpoint removal, timed interruption, explicit detach, and completion checks.
The installed debugger remains unpatched; game compatibility is not established.

## Reproduction

Reran the existing fixture check in its isolated user/network namespace and test
prefix, enabling `WINEDEBUG=+seh,+winedbg` only for that diagnostic invocation.
The checked-in runner and installed WineDbg were not changed. No debugger was
attached to the game.

The [diagnostic log](../recordings/winedbg-crash-diagnostic.log) records this order:

1. The proxy includes attach-helper thread `0x104` when installing the watchpoint.
2. The fixture's custom exception reaches GDB, is forwarded back, and its vectored handler returns `EXCEPTION_CONTINUE_EXECUTION`.
3. Helper thread `0x104` exits; the worker reaches a hardware-watchpoint stop with the counter at `2`.
4. GDB sends removal packet `z2,140003000,4`; WineDbg faults before replying.

This corrects the earlier description of a crash during exception forwarding:
the detailed trace proves forwarding succeeded before the cleanup crash.

## Fault and caller

The installed executable retains function symbols. The
[saved disassembly](../recordings/winedbg-crash-disassembly.txt) records its SHA-256
and the relevant machine instructions.

| Address | Installed instruction/path |
| --- | --- |
| `0x14001e262` | `be_x86_64_remove_Xpoint`: `and QWORD PTR [r8+0x70],rax` |
| `0x14004c451` | `gdbctx_delete_xpoint`: indirect call to the CPU backend removal function; return address `0x14004c457` |
| `0x140054ad4` | `packet_delete_breakpoint` leftover-entry cleanup: `xor r8d,r8d`, passing a null context |
| `0x140054ad7` | Calls the deletion helper; return address `0x140054adc` |

The exception dump confirms `R8=0`, `RAX=0xfffffffffffffffe`, a write access
violation at address `0x70`, and those two return addresses in the stack.
The invalid write therefore targets the debug-register field of a null context.
This is direct runtime evidence, not only a source-based hypothesis.

## Source cross-check and repair location

Wine's [proxy source](https://github.com/wine-mirror/wine/blob/master/programs/winedbg/gdbproxy.c)
keeps watchpoint records per thread. Its breakpoint-deletion handler first removes
entries for threads with obtainable contexts, then cleans remaining entries by
passing a null context to the same deletion helper. That helper still invokes
the CPU backend. The [x64 backend](https://github.com/wine-mirror/wine/blob/master/programs/winedbg/be_x86_64.c)
dereferences the supplied context to disable the hardware debug-register entry.
The installed machine code confirms the same problematic path; upstream master
is a cross-check, not a claim about the installed source revision.

The narrow repair belongs in proxy leftover-entry cleanup: discard bookkeeping
for an exited thread without invoking hardware-register removal with a null
context. Preserve register cleanup for live threads and memory restoration for
software breakpoints. Merely swallowing the GDB error or suppressing the fixture
exception would not repair this failure.

## Draft fix and regression check

The [draft patch](../patches/winedbg-null-context.patch) changes the shared deletion
helper: call the CPU backend when a context exists or the entry is a software
breakpoint. Otherwise remove the orphaned hardware entry's bookkeeping only.
Existing backend-failure logging and list removal/free behavior are preserved.
Inspected all six helper call sites in `packet_delete_breakpoint`: three pass
live contexts and three pass null contexts during leftover-entry cleanup.

The patch was checked and applied only to a temporary source copy from Wine
commit `c37cb58e4c05d31ad3cec0112dc57fba68c1893e`. This is a source-level draft,
not a patch against a verified Proton source checkout. Installed binaries and
the game were not modified.

Run the [isolated function regression](../tools/check_winedbg_cleanup.py) with the pinned
source (requires the existing Python, Git, Clang, and sanitizer runtime):

```sh
curl -fsSL https://raw.githubusercontent.com/wine-mirror/wine/c37cb58e4c05d31ad3cec0112dc57fba68c1893e/programs/winedbg/gdbproxy.c -o /tmp/fh6-gdbproxy.c
python3 tools/check_winedbg_cleanup.py /tmp/fh6-gdbproxy.c
```

The check uses `git apply --check`, patches a temporary copy, extracts the actual
helper, and compiles it with stub types/backends and address/undefined-behavior
sanitizers. The original helper fails on a null-context hardware entry; the
patched helper passes all 16 cases: four breakpoint types, context present or
absent, and backend success or failure. Assertions verify register clearing,
software instruction restoration, backend error reporting, and list unlinking;
the sanitizers also check memory handling. This is not a Wine process/thread test.

The patch does not repair the caller's existing handling of failed live-thread
context reads/writes. In particular, a failed read can leave an entry for the
leftover pass; skipping its backend call does not establish that hardware
registers were cleared. No successful detach may be inferred from these tests.

The [subsequent isolated build](proton-source.md) exercised the patched debugger
against the fixture, including helper-thread exit, watchpoint removal, timed
interruption, explicit detach, and completion afterward. The runner remains
unsafe to transfer to the game because its failure cleanup can terminate its
fixture. Step 2 of 5 remains incomplete; movement and spawning remain untested.
