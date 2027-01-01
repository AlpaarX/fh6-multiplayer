# Multiplayer source map

**Start at [src/launcher/launcher.c](../src/launcher/launcher.c) for the launcher and [src/vehicles/vehicle_runtime.h](../src/vehicles/vehicle_runtime.h) for the shared native adapter, or [src/client/client.c](../src/client/client.c) for the production game helper.** `make client` builds `build/fh6-client.exe`; the historical `spawn_once.exe` remains a research executable.

The classification below follows the current Makefile, C includes, and Python imports. “Older” describes a standalone investigation workflow, not proof that its code can be deleted. Feature confirmation and deferred work remain in [TASKS.md](../TASKS.md).

## Core: `src/`

The [directory guide](../src/README.md) lists the subsystem folders. All source files across these folders participate in the current launcher/helper build, directly or through included/embedded code. Some runtime paths are optional or diagnostic.

| Directory | Files | Relevance |
| --- | --- | --- |
| [`src/client/`](../src/client/) | [client.c](../src/client/client.c), [session_runtime.h](../src/client/session_runtime.h) | Production helper build boundary and shared network join/retry/leave orchestration. |
| [`src/launcher/`](../src/launcher/) | [launcher.c](../src/launcher/launcher.c), [launcher_relay.h](../src/launcher/launcher_relay.h), [launcher_updater.c](../src/launcher/launcher_updater.c), [launcher_stack.S](../src/launcher/launcher_stack.S), [server_status.h](../src/launcher/server_status.h), [server_bookmarks.h](../src/launcher/server_bookmarks.h), [server_browser.h](../src/launcher/server_browser.h) | GUI, built-in relay, signed-update starter, saved endpoints, bounded public discovery, authenticated connection settings, and native stack support. |
| [`src/vehicles/`](../src/vehicles/) | [vehicle_runtime.h](../src/vehicles/vehicle_runtime.h), [spawn_once.c](../src/vehicles/spawn_once.c), [spawn_command.c](../src/vehicles/spawn_command.c), [spawn_command.h](../src/vehicles/spawn_command.h), [remote_model.c](../src/vehicles/remote_model.c), [remote_model.h](../src/vehicles/remote_model.h), [module_route.h](../src/vehicles/module_route.h), [module_hook.S](../src/vehicles/module_hook.S), [spawn_hook.S](../src/vehicles/spawn_hook.S) | Production and research entries compose vehicle_runtime.h; spawn_once.c is the research wrapper. Owns remote-car creation, update callbacks, and cleanup. |
| [`src/motion/`](../src/motion/) | [pose_network.h](../src/motion/pose_network.h), [pose_wire.h](../src/motion/pose_wire.h), [pose_smoothing.h](../src/motion/pose_smoothing.h), [engine_state.h](../src/motion/engine_state.h) | Native pose packets, sender-timed interpolation, and vehicle presentation state. |
| [`src/session/`](../src/session/) | [session_network.h](../src/session/session_network.h), [session_wire.h](../src/session/session_wire.h), [server_spawn.h](../src/session/server_spawn.h), [chat_ui.h](../src/session/chat_ui.h) | Identity/chat/control messages, join placement, input handling, and text publication. |
| [`src/ui/`](../src/ui/) | [frame_renderer.c](../src/ui/frame_renderer.c), [frame_ui.h](../src/ui/frame_ui.h), [frame_ui_host.h](../src/ui/frame_ui_host.h), [player_projection.h](../src/ui/player_projection.h), [player_tag.h](../src/ui/player_tag.h), [player_tag_sample.h](../src/ui/player_tag_sample.h) | Embedded DX12 renderer, chat/player-list drawing, and camera-relative name labels. |
| [`src/map/`](../src/map/) | [native_map.h](../src/map/native_map.h), [native_map_entries.h](../src/map/native_map_entries.h) | Game minimap and full-map marker integration. |
| [`src/audio/`](../src/audio/) | [audio_request_prototype.c](../src/audio/audio_request_prototype.c), [audio_request_prototype.h](../src/audio/audio_request_prototype.h), [audio_completion_bridge.c](../src/audio/audio_completion_bridge.c), [audio_completion_bridge.h](../src/audio/audio_completion_bridge.h), [audio_callback_adapter.c](../src/audio/audio_callback_adapter.c), [audio_callback_adapter.h](../src/audio/audio_callback_adapter.h), [audio_live.c](../src/audio/audio_live.c), [audio_live.h](../src/audio/audio_live.h), [audio_native_entries.h](../src/audio/audio_native_entries.h), [presentation_sweep.h](../src/audio/presentation_sweep.h), [presentation_host.h](../src/audio/presentation_host.h) | Compiled into or used by the helper/native module; prototype names do not mean unused. Some modes are diagnostic or deferred. |
| [`src/customization/`](../src/customization/) | [car_spec.h](../src/customization/car_spec.h), [customization_network.h](../src/customization/customization_network.h) | Compiled validation and replication code; customization transport is disabled unless FH6MP_CUSTOMIZATION=1. |
| [`src/native/`](../src/native/) | [native_probe.c](../src/native/native_probe.c), [move_once.c](../src/native/move_once.c), [airbreak.c](../src/native/airbreak.c), [air_control.h](../src/native/air_control.h), [integrity_guard.h](../src/native/integrity_guard.h), [move_hook.S](../src/native/move_hook.S) | Shared support headers remain helper dependencies; the experiment `.c` files are separate research entry points. |
| [`src/world/`](../src/world/) | [world_network.h](../src/world/world_network.h), [world_runtime.h](../src/world/world_runtime.h), [world_native.h](../src/world/world_native.h) | Host AI policy, session delivery, native named spawning blockers, and one-time AI cleanup. Locally verified; see [AI control](world-ai.md). Shared NPCs/destruction remain separate work. |

The inherited native experiment include chain has been removed. The helper and research executables now share `process_support.h`, `movement_support.h`, and `airbreak_support.h`; network session orchestration lives in `src/client/session_runtime.h`. Production excludes synthetic fixture headers. See [component boundaries](component-boundaries.md) for remaining coupling and verification.

## Standalone server: `server/`

`python3 -m server --config PATH` runs the standalone two-player server.
`config.py` validates versioned settings, `runtime.py` owns networking/status and
shutdown, `auth.py` handles provisioned admission/renewal/server controls, and
`local_host.py` manages a detached owner-local instance. Both legacy and
authenticated example configurations are shipped. Protocol copies are checked
against the developer reference codecs to prevent drift.

Optional `server/services/` contains canonical profile/economy services and
atomic component-version migrations; `tools/profile_server.py` and
`tools/economy_store.py` retain compatible entry points. They are not started by
the gameplay server and do not enable native runtime profile switching.
[Setup and limitations](../server/README.md) explain the remaining live/native
acceptance. [Solo spawn](solo-server-spawn.md) documents the implemented temporary
PostPhysics route and its relocated fixtures.

## Tests: `tests/`

`test_*.py` contains the Python regression suite; `test_*.c` contains native fixtures. Supporting fixture headers and assembly live alongside the tests. In particular,
`vehicle_lifecycle_fixture.h` and `vehicle_module_fixture.h` hold the research
helper’s synthetic lifecycle and relocated-module fixtures; production excludes them. `launcher_tests.h` supplies the research launcher's compiled self-test; the production launcher excludes it.

Run from the game installation directory:

```sh
make -C . test
```

The previous `python3 -m unittest discover -s multiplayer -v` command also works. Native fixture targets remain in [Makefile](../Makefile), for example `make -C . native-map-fixture`.

## Developer tools: `tools/`

These Python files support builds, reference protocols, simulated peers, diagnosis, or earlier experiments. Normal Windows multiplayer runs the C launcher/helper pair; it does not require these Python tools.

| Workflow | Files | When relevant |
| --- | --- | --- |
| Build and release | [build_spawn_hook.py](../tools/build_spawn_hook.py), [build_move_hook.py](../tools/build_move_hook.py), [build_frame_renderer.py](../tools/build_frame_renderer.py), [build_audio_callback_hook.py](../tools/build_audio_callback_hook.py), [build_launcher_package.py](../tools/build_launcher_package.py), [launcher_release.py](../tools/launcher_release.py), [prepare_update_key.py](../tools/prepare_update_key.py) | Compile embedded modules, package/sign releases, or test standalone audio modules. Packaging publishes a signed release; it is separate from make launcher. |
| Network reference and integration tests | [run_spawn.py](../tools/run_spawn.py), [run_network_test.py](../tools/run_network_test.py), [pose_demo_peer.py](../tools/pose_demo_peer.py), [pose_follow.py](../tools/pose_follow.py), [pose_protocol.py](../tools/pose_protocol.py), [session_protocol.py](../tools/session_protocol.py), [car_spec.py](../tools/car_spec.py), [customization_peer.py](../tools/customization_peer.py), [pose_relay.py](../tools/pose_relay.py), [lan_session.py](../tools/lan_session.py) | Simulate a peer, test packet formats, or run the earlier terminal-based LAN workflow. The GUI uses launcher_relay.h for its relay. |
| Current observation and checks | [watch_spawn_loading.py](../tools/watch_spawn_loading.py), [watch_presentation.py](../tools/watch_presentation.py), [watch_audio_state.py](../tools/watch_audio_state.py), [watch_latency.py](../tools/watch_latency.py), [verify_module_route.py](../tools/verify_module_route.py), [verify_spawn_contract.py](../tools/verify_spawn_contract.py), [benchmark_pose_jitter.py](../tools/benchmark_pose_jitter.py) | Inspect loading, native lifecycle, presentation, and timing. Some require explicit process/module arguments. |
| Earlier investigation tools | [capture.py](../tools/capture.py), [decode.py](../tools/decode.py), [check_winedbg_cleanup.py](../tools/check_winedbg_cleanup.py), [check_winedbg_proxy.py](../tools/check_winedbg_proxy.py), [decode_integrity_contexts.py](../tools/decode_integrity_contexts.py), [unwind_user_cpu.py](../tools/unwind_user_cpu.py), [inspect_social_native.py](../tools/inspect_social_native.py), [run_airbreak.py](../tools/run_airbreak.py), [run_move_once.py](../tools/run_move_once.py) | Telemetry, debugger investigations, native inspection, and standalone movement experiments. Not required to host/join through the launcher. |

`tools/native/frame_probe.c` is a standalone graphics probe; `tools/native/sample_user_cpu.c` is an earlier CPU-sampling tool. Neither is part of the launcher target. The existing `tools/rea` utility is preserved.

## Stable entry points at the top level

| File | Role |
| --- | --- |
| [run_launcher.py](../run_launcher.py) | Linux desktop/service entry point; starts the native launcher. Its existing path is retained. |
| [serve_windows_bundle.py](../serve_windows_bundle.py) | Serves update/download files; existing service entry point retained. |
| [serve_game_copy.py](../serve_game_copy.py) and [copy_game.ps1](../copy_game.ps1) | Optional LAN game-copy workflow. |
| [Makefile](../Makefile) and [ForzaMultiplayer.desktop](../ForzaMultiplayer.desktop) | Build commands and Linux launcher shortcut. |

Settings, the signing key, generated releases, recordings, and active launcher state keep their existing locations. Source organization does not publish an update or restart a session.
