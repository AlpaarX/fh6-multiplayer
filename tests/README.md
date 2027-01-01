# Regression tests and fixtures

Run the Python suite from the game installation directory:

```sh
make -C . test
```

`test_*.py` checks packet formats, transport, motion, launcher behavior, and developer-runner boundaries. Some Python tests compile small native checks. The Windows updater integration test is opt-in through `FH6_RUN_UPDATER_TESTS=1` and uses its own test prefix.

`test_*.c`, fixture headers, and `move_fixture_asm.S` exercise native code. `launcher_tests.h` is compiled into the launcher self-test. Native targets are listed in [Makefile](../Makefile); examples include `native-map-fixture`, `audio-live-fixture`, and `frame-fixture`. A fixture executable being built does not mean its Windows/GPU checks have been run.

See [the source map](../docs/source-map.md) for the corresponding production components.

`make -C . world-native-fixture` checks named AI blockers, one-time cleanup, pause/lease handling, and the captured native string-hash ABI with sanitizers. The helper's `--module-fixture` also checks independent world/player routes and server-policy permissions, persistence, stream/revision binding, and disconnect behavior.


Clean-checkout camera projection data is curated in
`tests/fixtures/camera-projection.json` (numeric view/far arrays only), with no
runtime pointer/identity metadata. Tests do not require ignored diagnostics.
Local-hosting checks use owned temporary server processes and configs; the
opt-in `FH6_RUN_NATIVE_LAUNCHER_TESTS=1` DNS fixture uses a fresh temporary Proton
prefix without game/GUI actions. Live evidence checks only parse explicitly
supplied files; fixture success never records a user observation.

`FH6_RUN_SYSTEMD_HOSTING_TESTS=1 python3 -m unittest tests.test_local_hosting_systemd -v`
is opt-in because it creates a temporary transient user service. It requires a
Linux systemd user manager and verifies bridge/server independence and graceful
shutdown using synthetic loopback configuration only. No game or existing service
is controlled. Standard source checks skip it.
