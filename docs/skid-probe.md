# Isolated local skid replay diagnostic

```sh
python3 tools/build_skid_probe.py
```

This builds a temporary staged research executable and prints its path. It does
not launch the helper, open a game process, or change the production build. The
staged helper accepts exactly `--module-observe`; it refuses network, trainer,
recovery, stop, chat, fixture and other modes before the shared parser can act.
Executable paths containing flag-like text cannot trigger those flags. The
builder records the temporary directory under ignored diagnostic output.

The diagnostic still requires explicitly selected captured payload data through
`FH6MP_SKID_PROBE_DATA` before any user-operated live run. Building it is not live
acceptance and does not authorize a game input or native call. Existing source
identity, native fingerprint, registered local-physics slot, payload and cleanup
checks remain. Never force-terminate a helper owning a callback or allocation.

## Fixed layout repair

Adding the diagnostic to the production audio/world callback exceeded its fixed
code region. The staged build now supplies a dedicated local skid callback. It
does not run audio, world policy or join-placement controllers. The normal module
trampoline still forwards the original callback, preserves its return and counts
active callbacks; the ordinary host owns installation, drain and restoration.

Production sources, compiler flags, the 32 KiB allocation and fixed ABI offsets
are unchanged. The staged linker explicitly orders diagnostic state after world
state so optimizer data ordering cannot move the established symbols:

| Symbol/region | Verified offset or bound |
| --- | --- |
| Resume / active / command | 4096 / 4132 / 4352 |
| Remote code | Starts 8192; ends before 28672 |
| Audio / world control | 28672 / 29696 |
| Diagnostic state | 30304; end within 32768 |

The verified staged build's remote region is 13,817 bytes and ends at `0x55f9`,
before audio control at `0x7000`. A future build must still pass the linker and
blob relocation/undefined-symbol checks; these limits are never relaxed.

## Offline verification

```sh
python3 -m unittest tests.test_skid_probe_build -v
```

The test rebuilds and relocates the actual staged callback into a synthetic host
process. It checks original forwarding/return, active accounting, pause and null
application deferral, cancellation, expired lease, changed identity, duplicate
physics registration, malformed payload, eight submissions/four stops,
idempotence, and cancellation during a callback that must drain before release.
A separately compiled seam executes the staged entry and checks unsupported-mode
refusal before side effects, including flag-like executable paths. No game is
opened. The full staged Windows executable also cross-compiles successfully.

These results repair diagnostic buildability only. Current two-PC tire-mark
acceptance and native Xbox/server profile switching remain separate work.
