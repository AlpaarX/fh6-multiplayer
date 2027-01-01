# Multiplayer documentation

For code navigation, start with [the source map](source-map.md). It distinguishes the multiplayer core, tests, developer tools, and earlier investigations.

For current status, read [tasks](../TASKS.md) and [the latest handoff](../PICKUP.md). For host `/npcs off` and `/npcs on`, see [server AI control](world-ai.md). Research documents preserve observations from their original dates; their status claims may be superseded.

1. **Using and updating multiplayer:** [Standalone server setup/configuration](../server/README.md), [private setup command](server-setup.md), [local hosting](local-hosting.md), [live acceptance](live-acceptance.md), [Launcher](launcher.md), [signed updates](launcher-updates.md), [LAN networking](networking.md), [game copying](game-copy.md).
2. **Remote cars and social features:** [Spawning](spawning.md), [native module routing](module-route.md), [remote models](remote-models.md), [motion smoothing](smoothing.md), [remote presentation](remote-presentation.md), [peer audio](peer-audio.md), [graphics-frame UI](frame-ui.md), [native map markers](native-map.md).
3. **Movement and stability research:** [Solo movement](solo-movement.md), [airbreak controls](airbreak.md), [airbreak stability](airbreak-stability.md), [integrity callbacks](integrity-callback-audit.md), [maintenance pause investigation](maintenance-pause-investigation.md), [ForzaLuna findings](forzaluna-findings.md).
4. **Early engine/debugger research:** [Original investigation log](investigation-history.md), [movement callers](movement-callers.md), [owner slot 60](owner-slot60.md), [post-physics dispatch](post-physics-dispatch.md), [observer detach](observer-detach.md), [Wine debugger crash](winedbg-crash.md), [Proton source](proton-source.md).

5. **Platform architecture:** [Component boundaries](component-boundaries.md), [launcher sessions](launcher-sessions.md), [admission protocol](admission-protocol.md), [dedicated control](dedicated-control.md), [solo spawn](solo-server-spawn.md), [profile API investigation](profile-api-investigation.md), [native economy evidence](economy-native-investigation.md), [profile transition contract](session-profile-transition.md), [release operations](release-operations.md), [release readiness](release-readiness.md), [upgrade rehearsal](server-upgrades.md), [diagnostic export](server-diagnostics.md), [support matrix](support-matrix.md), [gameplay release scope](gameplay-release-scope.md).

[Back to multiplayer](../README.md)

The [in-game trainer](trainer.md) documents standalone F6 controls, money, time,
and weather. [Server profiles](server-profiles.md) documents the experimental startup provider. Normal startup remains Xbox; switching profiles on join/disconnect is unfinished.
