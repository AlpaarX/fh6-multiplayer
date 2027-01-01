# Component boundaries

Updated 2026-11-04. This records the milestone-1 extraction, not completion of the
standalone-server roadmap. TASKS.md remains the canonical backlog.

## Current build boundaries

| Command / output | Responsibility |
| --- | --- |
| `make launcher-production` -> `build/launcher-ui.exe` | Fixture-free player launcher boundary at `src/launcher/launcher_production.c`; no `tests/` dependencies or synthetic worker dispatch. |
| `make build/ForzaMultiplayer.exe` | Research/compatibility launcher; retains isolated `--self-test`, synthetic worker, and fixture UI modes. |
| `make client` -> `build/fh6-client.exe` | Explicit production helper entry at `src/client/client.c`; excludes synthetic native/world fixture code and their `tests/` include dependencies. |
| `make spawn` -> `build/spawn_once.exe` | Existing research/compatibility helper; preserves fixture, module-fixture, and investigative tool paths. |
| `make research` | Builds spawn, airbreak, and movement investigation executables. It does not launch them. |
| `make trainer` -> `build/ForzaTrainer.exe` | Independent trainer application; existing native behavior and entry remain intact. |
| `make test` | Canonical Python discovery; selected tests compile native fixtures. Standalone native/GPU/live checks remain separate. |

Production and research helpers explicitly compose the shared native/vehicle
adapter in `src/vehicles/vehicle_runtime.h`, session join/retry/leave orchestration
in `src/client/session_runtime.h`, and process/session entry ownership in
`src/client/entry_runtime.h`. `src/vehicles/spawn_once.c` is now only the research
compatibility wrapper; the production entry no longer includes a research `.c`. Production refuses synthetic fixture CLI
modes instead of falling through to game preflight. Other historical diagnostic
modes have not all been removed from the shared entry. Packaging must explicitly
select `build/fh6-client.exe` to obtain the production fixture boundary.

## Native support extraction

The production path no longer includes `airbreak.c`, `move_once.c`, or
`native_probe.c`. Those executables now consume the same explicit shared modules:

| Module | Responsibility |
| --- | --- |
| `src/native/process_support.h` | Checked process reads, supported executable digest/PE identity, vehicle/controller lookup. |
| `src/native/movement_support.h` | Player identity, thread quiescence, checked writes, hook allocation/restoration. |
| `src/native/airbreak_support.h` | Native connection, cancellation, callback/integrity restoration, lease and post-cleanup observation helpers. |
| `src/client/session_runtime.h` | Existing network join/retry/leave orchestration, extracted without changing its policy. |
| `src/client/entry_runtime.h` | CLI compatibility, exclusive session mutex, cooperative stop-event setup, dispatch and handle release; shared by production/research compositions. |
| `src/vehicles/vehicle_runtime.h` | Shared native vehicle adapter and creation/playback/cleanup lifecycle; contains no executable entry point. |
| `src/client/diagnostic_runtime.h` | Compatibility solo hotkeys, exact idle recovery, window inspection and trainer world checks; explicitly composed before CLI entry. |
| `src/audio/presentation_host.h` | Checked host-side audio fingerprint/API resolution; native callback state/layout remains in audio_live. |
| `tests/vehicle_lifecycle_fixture.h`, `tests/vehicle_module_fixture.h` | Synthetic ownership/lifecycle and relocated module/model/map/join fixtures; guarded out of production. |
| `tests/native_move_fixture.h`, `tests/native_airbreak_fixture.h` | Synthetic self-process fixtures used by research builds; absent from the production dependency closure. |

These are static implementation headers because the existing helper composes a
single translation unit and shares private native state. They establish explicit
ownership and remove executable-entry macro renaming from the native dependency
chain. They do not yet provide independent object-file linkage or a public native
API. Native/PIC structures, generated modules, fingerprints, and cleanup paths
were preserved. Research synthetic fixtures now live under tests rather than inside
the vehicle backend. Compatibility diagnostic commands and optional host audio
preflight have explicit modules, composed in the same order. Vehicle creation,
playback, customization and cleanup still share the vehicle lifecycle backend;
independent object linkage and deeper presentation separation remain work.

## Ownership for further work

| Component | Owns |
| --- | --- |
| Launcher | Player UI, saved connection settings, starting/stopping its own client; optional controls for a separate local server. |
| Client / native adapters | Game-build validation, session orchestration, local native object ownership and presentation. |
| Server | Admission, membership, configuration, authoritative policy, persistence and administration; extraction is a separate milestone. |
| Protocol / tests | Wire formats and capabilities; isolated regression fixtures and compatibility checks. |
| Release / research tools | Packaging and reproducible delivery versus opt-in investigations; existing tools/service entry paths remain compatible. |

Canonical profile/economy services now live in `server/services/`, with atomic
component-versioned migrations and compatibility wrappers at the existing tools
paths. Generic packaging/check/review tooling lives in `release/`; the private
signed LAN publisher keeps its existing entry point. The standalone server also
ships an owner-local hosting controller, separate from player lifecycle. The production launcher now defines
`FH6_LAUNCHER_PRODUCTION` through its explicit wrapper. Research compiles the
shared launcher directly and retains its compiled self-test. The production
translation unit excludes `launcher_tests.h`, synthetic child output, fixture UI
selection, and worker-fixture process creation. Fixture/self-test arguments exit
with status 64 before Winsock initialization, settings writes, window messages,
or helper startup; they cannot fall through into a normal game connection.

The production launcher preserves authentication credentials, status discovery,
error handling, and cooperative helper cleanup. Fresh settings default to
`127.0.0.1`; existing saved addresses are unchanged. A standalone client preview
without a configured updater/reload route reports manual package updates. Its
build has no signing-key or updater-starter dependency. Packaging must select
`build/launcher-ui.exe` together with `build/fh6-client.exe` for this boundary;
`build/ForzaMultiplayer.exe` remains the research launcher for existing tools.

## Source and private runtime data

A Git repository has been initialized without staging or committing files. Ignore
rules exclude signing keys, configured room/launcher state, profile databases,
generated executables/packages, logs and raw captures. Curated `tests/fixtures/`
binary evidence remains eligible for version control. Existing private files and
recordings were preserved in place; no key rotation, data migration or deletion
was performed. Review any new configured deployment file before staging it.

## Verification

`make client spawn airbreak move-prototype all trainer` cross-compiles the helper,
research executables, probe fixtures and independent trainer. Compiler dependency
inspection of `src/client/client.c` confirms no `tests/` dependency and no native
experiment `.c` includes. `make native-map-fixture world-native-fixture
world-loading-fixture independent-trainer-fixture` exercises the relevant native
map, world/lease/loading and independent trainer paths, with sanitizers where
configured by those targets. These checks passed after extraction; no live game,
GPU, two-PC or Internet check was performed by this refactor.


For the launcher, compiler dependency inspection of
`src/launcher/launcher_production.c` with only `-I. -Isrc` confirms no `tests/`
dependency. Its native build shares the existing GUI link libraries. Isolated
production refusal checks must exit 64 for fixture/self-test arguments and create
no launcher settings or self-test report. The research `--self-test` remains an
isolated Proton check; it never opens the running game's prefix. User-driven
visual/two-PC acceptance remains separate from this build-boundary verification.

## Backend extraction verification

The extracted function bodies and order reconstruct the preceding vehicle
implementation byte-for-byte. Production dependency inspection confirms the
diagnostic/audio/entry/session modules are composed without test headers or the
research entry. `make client spawn trainer` passes. The research module fixture
and production fixture refusal passed in a separate temporary Proton prefix.
An explicit native child-process capture records `MODULE_FIXTURE=PASS` with
restoration/allocation release and production refusal exit 2 before game access.
Five focused solo/control/profile-admission checks also pass. These synthetic
checks do not open the game or establish live acceptance.
The skid/world research probe host anchors remain in `vehicle_runtime.h`.
