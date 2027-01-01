# Multiplayer core

Start with [launcher/launcher.c](launcher/launcher.c) for the GUI/host relay or [client/client.c](client/client.c) for the production game helper. Session/process orchestration lives in [client/session_runtime.h](client/session_runtime.h) and [client/entry_runtime.h](client/entry_runtime.h); compatibility diagnostic commands live in [client/diagnostic_runtime.h](client/diagnostic_runtime.h), and checked audio setup lives in [audio/presentation_host.h](audio/presentation_host.h); the shared native adapter is [vehicles/vehicle_runtime.h](vehicles/vehicle_runtime.h). [vehicles/spawn_once.c](vehicles/spawn_once.c) is the research compatibility wrapper.

| Directory | Responsibility |
| --- | --- |
| [client/](client/) | Production helper entry and shared network session orchestration |
| [world/](world/) | Dedicated/legacy AI policy, temporary solo placement route, native spawning blockers, and cleanup |
| [audio/](audio/) | Native audio requests, callbacks, engine/wheel presentation, and diagnostic sweeps |
| [session/](session/) | Session messages, chat/input handling, and host-defined join spawn |
| [trainer/](trainer/) | Separate Forza Trainer application entry, menu, native clock, airbreak and NPC controls; see [status and controls](../docs/trainer.md) |
| [profiles/](profiles/) | Optional startup save provider, server profile identity/room checks, and bounded native save snapshots; see [server profiles](../docs/server-profiles.md) |
| [ui/](ui/) | DX12 renderer, shared UI state, camera projection, and above-car labels |
| [map/](map/) | Native minimap and full-map markers |
| [vehicles/](vehicles/) | Helper entry point, remote cars, spawn commands, and native update hooks/lifecycle |
| [motion/](motion/) | Pose transport, wire layout, smoothing, and shared vehicle state |
| [customization/](customization/) | Optional parts/livery/tuning transport and specification validation |
| [launcher/](launcher/) | Production/research GUI boundaries, local standalone hosting, asynchronous DNS/discovery, legacy relay, and updater support |
| [native/](native/) | Shared memory/probe support, earlier movement/airbreak code, and integrity guards |

[The source map](../docs/source-map.md) explains each file and which paths are optional or diagnostic. The helper uses explicit shared support headers in `native/`; historical experiment executables are separate entry points. See [component boundaries](../docs/component-boundaries.md).

Cross-subsystem includes use paths relative to `src/`, such as `audio/audio_live.h`. Builds add `-Isrc`; position-independent-code builders do the same explicitly. This makes dependencies visible without adding every subsystem to the include search path.

Build from the game installation directory:

```sh
make -C . launcher
```

Python build helpers are in `../tools/`; tests and native fixtures are in `../tests/`. Generated files remain in `../build/`.
