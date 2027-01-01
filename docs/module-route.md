# Engine-owned multiplayer playback route — 2026-11-01

Network mode now selects this route by default. The older application hook
remains available only through --application-network for diagnostics.

The old path stops applying poses for 1000 ms every 10000 ms while its
application instruction patch and integrity callback are restored. The new
route replaces only one live CarModule instance's primary vtable pointer with
a cloned table. Slot +0x38 forwards the original PostPhysicsUpdate first, then
runs the existing native command. All other slots and the preceding RTTI
pointer are copied. No engine callback queue is edited externally.

The module was resolved from the existing module root, not a guessed object.
Its original table is base+0x694ee88 and its +0x38 entry is base+0x1a6c6e0.
Both are checked before installation. This build uses the exact supported
executable and the same original code/callback preflight checks as before.
The original callback receives the original receiver and float argument;
the fixture also verifies a sentinel integer return survives forwarding.

Installation and restoration suspend and validate the target thread set,
refuse active callbacks or saved instruction/register pointers into the
allocation, compare the expected vtable before writing, and verify the result.
After restoration, a grace period and a conservative live stack/register scan
must complete before the mapping is freed. Uncertain mappings are retained,
never freed underneath a possible return/call target. Native car references
and requests must finish unloading before callback removal, as on the old path.

The native command remains in a 4096-byte RX page, with its control block in a
separate RW page. Remote model preparation now occupies a third RX page; the
module allocation and release guards cover all12288bytes (see remote-models.md). The cloned table is stored in the second page at +6144,
after the 1024-byte command capacity. Generated module text plus constants is
4036 bytes; offsets active=4132 and context=4352 match the existing helpers.
The original instruction hook, integrity callback, and periodic maintenance
window remain unchanged for the legacy path.

## Validation

- Isolated legacy fixtures and module forwarding/lifecycle fixtures pass.
- Python regression suite: 24 tests pass with required loopback sockets enabled.
- First live observer: log recordings/spawn-module-observe-20261101-112957-359210.log.
  Receiving frames on Windows thread 304, matching the earlier app hook.
  Independent read-only restoration check: recordings/module-observer-restored-20261101.json.
- Short local network trial: recordings/network-test-20261101-113239-920321.log
  and .json. 1999 native pose updates; maximum observed host-sampled update
  gap 84 ms; no maintenance windows. Native unload, vtable restoration,
  allocation release and 60-second game survival all passed, exit 0.
- Two-minute local trial: recordings/network-test-20261101-113432-796148.log
  and .json. 8560 pose updates; maximum observed gap 89 ms; XYZ span
  (1.594, 0.067, 2.540) m and yaw span 0.360 rad. Runtime health checks
  repeatedly verified the original app instructions and integrity callback.
  Native removal, original vtable restoration, allocation release and the
  subsequent 60-second survival check passed, exit 0. Independent read-only
  cleanup: recordings/module-network-long-cleanup-20261101.json.
- Windows was cross-compiled, not live-tested with this route. Previous real
  Linux+Windows connectivity was user-confirmed with the earlier helper.

The cadence measurement records the time between host observations of a
changed native update count. It includes host sampling/scheduling delay;
it is not a direct render-frame timing measurement. These bounded tests
exclude the former roughly 1000 ms periodic gaps; they do not prove behavior
under every load, pause, network condition or future game version.

Developer commands:

    python3 tools/run_spawn.py --module-fixture
    python3 tools/run_spawn.py --module-observe
    python3 tools/run_network_test.py --module-route --background

These live modes own the same exclusive spawn-session mutex. Do not run
with airbreak or another native car helper. F7/launcher stop and disconnect
still use native unload and cooperative cleanup. The test runner owns only
its relay and simulated peer, and waits for the native owner to finish.
