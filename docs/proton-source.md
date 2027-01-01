# Matching Proton source and isolated WineDbg build

Latest result: the [live observer exited cleanly but the game then exited
unexpectedly](observer-detach.md). A pending-exception detach defect was
subsequently reproduced and repaired on the fixture. The newer observer also
failed a live post-detach stability check; further game attachments are stopped.
Fixture success does not establish game stability.

The installed version label is `1791989105 experimental-11.0-20261014-x86_64`,
Steam build ID `25936768`. Valve's matching
[Proton tag](https://github.com/ValveSoftware/Proton/tree/experimental-11.0-20261014)
resolves to `7a94df49e4695fc101fd47d614166e69c43d9669`; its `wine` gitlink is
`7fc704ef49c50e9702c9983a5250d5738697bb04`, also tagged
`experimental-wine-11.0-20261014` in Valve's Wine repository.

[Recorded provenance](../recordings/proton-source-provenance.json) includes the
gitlink, installed debugger hash, and rebuilt test executable hash. This identifies
the official source corresponding to the installed version label; it does not
prove a bit-for-bit reproduction of Valve's binary or its build environment.

## Build completed

Source: `/home/alpaar/.cache/fh6-winedbg/wine`.
Build: `/home/alpaar/.cache/fh6-winedbg/build`.
Test executable: `/home/alpaar/.cache/fh6-winedbg/fh6_winedbg_test.exe`.
The source/build directories together occupy approximately 505 MiB.

The [cleanup patch](../patches/winedbg-null-context.patch) applied cleanly to the
matching source and passed the 16-case isolated function regression there.
Generated source files came from Wine's `autogen.sh`; the deliberate debugger
change is confined to `programs/winedbg/gdbproxy.c`.

Used installed Autoconf, Make, GCC, Clang, LLD, Bison, and Flex to build the x64
WineDbg target and its prerequisites. No packages, SDK image, or system services
were installed. Docker was available, but no Proton SDK image was cached.
Valve's [full Proton build instructions](https://github.com/ValveSoftware/Proton/blob/7a94df49e4695fc101fd47d614166e69c43d9669/README.md)
describe the container build; this narrower host build produced only the debugger
and required tools/import libraries, not a complete Proton distribution.

After applying the patch, the effective build steps were:

```sh
cd /home/alpaar/.cache/fh6-winedbg/wine
./autogen.sh
cd ../build
../wine/configure --enable-win64 --disable-tests --enable-winedbg
make -j4 programs/winedbg/x86_64-windows/winedbg.exe
```

The original configure invocation also included `--without-all`, which this
revision ignored as unrecognized. The explicit Make target limited the build.
Configuration and build output remain in `build/configure.log` and
`build/winedbg-build.log`. The test copy has a unique basename: the first attempt
using the name `winedbg.exe` selected the stock built-in debugger and reproduced
its old crash. A unique name and native override selected the rebuilt executable;
the [module-load trace](../recordings/winedbg-patched-fixture-native.log) records its
path and a successful watchpoint/removal/detach run.

## Fixture validation

The fixture runner now accepts `FH6_FIXTURE_WINEDBG` for an isolated test binary,
sets the corresponding native-load override, and also checks timed interruption.
Its default still selects the installed debugger, which remains unpatched.

```sh
FH6_FIXTURE_WINEDBG=/home/alpaar/.cache/fh6-winedbg/fh6_winedbg_test.exe \
unshare --user --map-root-user --net --fork /bin/sh -c 'ip link set lo up
python3 tools/check_winedbg_proxy.py'
```

The extended run identified writer thread `232`, forwarded both handled
exceptions, removed the watchpoint after an attach-helper thread exited, and
stopped the resumed fixture in 0.258447 seconds after scheduling a 0.25-second
interrupt. GDB reported that interrupt as a generic `StopEvent` at Wine's
`DbgBreakPoint`, rather than a Python `SignalEvent`. The check requires that
the timer fired, a new stop arrived, the selected thread is stopped, and the
fixture has not finished. It then explicitly detaches and requires the fixture
to complete all twenty increments with exit status zero.

Results are appended to
[the extended fixture log](../recordings/winedbg-patched-fixture-test.log).
An earlier run there failed because the test expected a different GDB event
subclass; it is preserved. Two consecutive corrected runs passed, with interrupt
times of 0.258447 and 0.257119 seconds. Fixture failure cleanup
remains fixture-only and must never be used against the game.

Step 2 of 5 remains incomplete overall: the fixture workflow is now demonstrated,
but no game thread/update phase or safe movement invocation point is established.
The host-game/network-namespace access problem also remains unresolved.
The installed Proton binary and game configuration were not modified; movement
and second-car creation/removal remain untested.
