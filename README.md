# Private multiplayer

Start with [launcher instructions](docs/launcher.md) for the two-player LAN client, or [standalone server setup](server/README.md) to host without a game or launcher. The dedicated server supports private legacy sessions and provisioned authenticated sessions with server-assigned slots, automatic renewal, and server-owned world control. The launcher can manage a separate local server and resolve ASCII hostnames. Native authenticated gameplay and public Internet hosting still need live acceptance; runtime profile switching remains unfinished.

Server owners can generate a new private authenticated configuration with `python3 -m server.setup NEW_DIRECTORY`; see [the setup guide](docs/server-setup.md). This creates files without starting a server.

See the [support and acceptance matrix](docs/support-matrix.md) for what the current preview implements and what still needs live verification.

## Where to look

- **Current work:** [TASKS.md](TASKS.md) tracks the launcher and standalone-server roadmap; [PICKUP.md](PICKUP.md) is the latest development handoff.
- **WIP = work in progress:** [WORK_IN_PROGRESS.md](WORK_IN_PROGRESS.md) contains accumulated implementation notes, including older and superseded states.
- **Usage and technical documentation:** [docs/README.md](docs/README.md) indexes feature guides and historical research.
- **Source and tests:** [src/](src/README.md) contains the native multiplayer core, organized by subsystem; [tests/](tests/README.md) contains regression tests and fixtures; [tools/](tools/README.md) contains developer scripts. [The source map](docs/source-map.md) explains which files are core, optional, or earlier investigations.

## Directory layout

| Location | Contents |
| --- | --- |
| `server/` | Standalone Python server, validated configuration example, and source-only packaging |
| `src/`, `tests/`, `tools/` | Native core, regression fixtures, and developer/investigation scripts |
| `release/` | Credential-free review artifacts, check receipts, pinned toolchain, and release review gate |
| `docs/` | Feature guides, architecture notes, and historical investigation |
| `build/` | Generated executables, DLLs, packages, and signed update releases |
| `recordings/`, `diagnostics/` | Captures, fixture output, logs, and research evidence |
| `launcher-state/`, `launcher-state-fixture/` | Runtime settings/logs and isolated launcher fixture state |
| `patches/`, `vendor/` | Debugger patches and third-party source |

The directory grew through native-game research, networking, launcher updates, and presentation work. Generated evidence accounts for most files. Preserve it when investigating regressions; generated output and runtime state can also be referenced by existing tools.

## Development checks

From the game installation directory:

```sh
make -C . test
```

Some tests compile native fixtures or use the installed Proton toolchain. See individual feature guides for native and live-game checks. Historical telemetry and movement instructions are preserved in [the original investigation log](docs/investigation-history.md).
