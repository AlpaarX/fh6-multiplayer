# Release readiness and offline evidence

The release checks now run in a clean, game-less Docker environment with a locked
toolchain. They certify offline source/build/artifact consistency. A successful
review gate does not establish live gameplay, two physical PCs, Internet operation,
or permission to publish. Active game files, databases and publisher identities
are not inputs to the clean image.

## Locked build environment

`release/Containerfile` pins the official Arch base to:

```
archlinux@sha256:767de6eaa40dcfeda5263a48737ea03a782caabdf3a403b6e6a203c7fd333681
```

Packages resolve from the [official 2026-11-03 archive snapshot](https://archive.archlinux.org/repos/2026/11/03/).
`release/toolchain.lock.json` records both repository database hashes and all 210
installed package versions. `python -m release.verify_toolchain` checks the exact
inventory and required Wine development files before source is copied into the
image. Package signature verification remains enabled.

| Tool | Verified package version |
| --- | --- |
| Clang / LLD / LLVM | 23.1.4-1 |
| Wine development headers/import archives | 11.21-1 |
| Python | 3.14.9-1 |
| GCC | 16.2.1+r23+gd564253eb6c8-1 |
| Make / OpenSSL | 4.4.1-3 / 3.6.5-1 |

The pinned base, snapshot and inventory make dependency drift visible. The check
does not promise bit-identical Windows binaries across different compilers or
hosts; exact production binary hashes are bound by each native receipt.

## Run and retain check receipts

From the multiplayer root:

```sh
docker build -f release/Containerfile -t fh6-clean-check .
docker run --name fh6-offline-review fh6-clean-check python -m release.check source --receipt build/check-source.json
```

Run source and native checks in the same isolated checkout/container before
packaging. For a local working-tree review, the corresponding commands are:

```sh
python3 -m release.check source --receipt build/check-source.json
python3 -m release.check native --receipt build/check-native.json
```

Receipt paths must be new; old green receipts are not silently overwritten.
Receipts bind the current source fingerprint; native receipts also bind both
production executable hashes. Source changes during a check turn its result into
failure. The fingerprint covers code, top-level launch/service entry scripts,
Makefile, Docker/ignore/CI files, public config examples, the toolchain lock,
curated fixture data and the MinHook notice. Raw captures, runtime state, private
credentials, databases and build output are excluded. Documentation prose is not
part of the code fingerprint; server package bytes are separately compared with
the current allowlisted source.

The GitHub workflow uses the same pinned container for source tests, native checks,
unsigned packaging and the final gate. Actions are pinned to reviewed commit IDs.
The workflow configuration is present; no remote GitHub run was triggered here.

## Match artifacts to tested source and binaries

Build a matching version, then verify it against the receipts:

```sh
python3 -m release.server_release --version 0.1.0-review
python3 -m release.client_release --version 0.1.0-review
python3 -m release.gate --client build/client-releases/fh6-client-0.1.0-review.zip --server build/server-releases/fh6-server-0.1.0-review.zip --source-receipt build/check-source.json --native-receipt build/check-native.json --output build/review-gate.json
```

The gate rejects mismatched versions/protocols, stale or failed receipts, binaries
not recorded by native checks, stale server sources, tampered files, duplicate or
unsafe ZIP entries, extra configured credentials, and non-generic client settings.
Client instructions and third-party notices must match current templates too.
It returns `review-ready`, `signed: false`, `live_acceptance: not-established`, and
`publication: not-performed`. Receipts are local operator evidence, not a signed
remote attestation; do not accept receipts from an untrusted download as proof
that checks ran. Known receipt fields have strict types and bounded counts; native
receipts require exactly the two production executable hashes. Unknown receipt
fields are permitted only as unused additive metadata. Manifest capacity and
protocol numbers require exact integers, so booleans and floats are refused.

If detached signatures already exist, pass all three explicit options:
`--client-signature CLIENT.sig --server-signature SERVER.sig --public-key TRUSTED.pub`.
The gate uses OpenSSL SHA-256 verification against that explicitly trusted public
key and rejects bad or partial signature inputs. It never loads a private key,
signs an artifact, installs anything, updates a feed, or publishes. The unsigned
manifest marker remains accurate even when external signatures verify.

## Canonical service and hosting packaging

The standalone source allowlist now includes `server/local_host.py` and optional
`server/services/{profiles,economy,migrations}.py`, with package initializers.
Including those files does not start a profile service, install a save provider,
or activate runtime profile switching. The old `tools/profile_server.py` and
`tools/economy_store.py` paths remain compatibility wrappers; the optional private
provider packager includes their canonical implementations so extracted tools work.
That older provider bundle is private-room software and is not a public generic
client package. Its tests use isolated dummy inputs rather than the installed
room configuration.

The generic client remains a separate credential-free Windows-style ZIP. Its
Local server menu uses the separately downloaded server controller/configuration;
Windows needs an installed Python executable. Linux hosting controls use the
installed project's launcher bridge, which is not bundled in that six-member ZIP.
Direct Wine users may run the standalone server command separately.

## Verified result and remaining gates

Latest clean image run on 2026-11-05: **291 tests total, 287 passed,
4 opt-in checks skipped**. Production/research/trainer builds and native
map/world/loading/trainer fixtures pass. Matching **0.1.0-preview.7** client/server
ZIPs pass the strict review gate. Receipts, exact production binaries and full
check log: `build/resume-review-20261105/`. Pinned image and container:
`fh6-resume-check-20261105`. Source fingerprint:

```
46456b097cd10e7ca0cb35333fafc57eadfcbf15e73712129f09fc7c45dd80eb
```

This run verifies capability negotiation, the stricter schema-2 acceptance
collector, current-service recovery checks, and native investigation/ancestry
tools alongside the existing suite. Packaging used matching container binaries
and checked source. No game/runtime volumes were mounted. Fresh preview.7
acceptance evidence remains **PENDING**, with no logs or manual observations.

Previous clean image run on 2026-11-04: **242 tests total, 238 passed,
4 opt-in checks skipped**. Production/research/trainer cross-compilation and native
map/world/loading/trainer fixtures pass. Matching **0.1.0-preview.6** client/server
ZIPs pass the strict review gate. Final source fingerprint:

```
47ecd472991098ff39e0c209468781f591f9ae0ef87169b4960a4df33029388d
```

Receipts and matching container-built production binaries are retained in
`build/setup-review-20261104/`; container `fh6-setup-check-20261104`, image
`fh6-setup-check`. The source digest and both extracted binary hashes were checked
against receipts before packaging. No host game/runtime/build volume was mounted.
Separately, the opt-in Linux systemd integration test passed using only a temporary
loopback server; visual GUI and Windows behavior remain separate acceptance.

The source now includes private authenticated setup, further client backend
separation and a repaired staged skid probe. Seven setup tests exercise actual
UDP admission and native credential parsing; the relocated diagnostic callback
and full staged Windows executable also pass. Source prerequisites now include
the LLVM tools used by this fixture, with explicit preflight errors.

The source also includes filtered server diagnostics and an isolated storage
upgrade/rollback rehearsal. Eight upgrade and seven diagnostics tests pass as part
of the suite. The rehearsal validates restoration of a backup, not compatibility
with every old application version. Earlier clean-source failures exposed a
missing build directory and ignored camera fixture; both remain fixed.

Still required before a signed gameplay release: user-operated live acceptance,
Windows controller ACL/runtime acceptance, visual Linux GUI acceptance,
actual deployment/older-binary rollback compatibility, and the native profile/economy work described in
TASKS.md. Database migration implementation and tests are tracked separately.
No real signing, deployment, active database migration or publisher-key access was
performed by this release-readiness work.
