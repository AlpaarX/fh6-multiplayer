# Developer tools

[The source map](../docs/source-map.md#developer-tools-tools) groups these scripts into build/release tools, network reference/integration tools, observation tools, and earlier investigations.

Run scripts from the repository root, for example:

```sh
python3 tools/pose_demo_peer.py --help
```

Build and release scripts still use `build/` and the existing settings/signing-key locations. Run `make launcher` for a local build. `build_launcher_package.py` publishes a signed update, so it is a separate release action.

AI diagnostics are `probe_spawn_gates.py` (read-only by default), `build_world_gate_probe.py` (isolated diagnostic helper build), and the earlier `probe_world.py` / `probe_population.py` probes. The working implementation is in `src/world/`; see [server AI control](../docs/world-ai.md). The earlier loading-gate and population-cap probes do not implement complete AI suppression.
