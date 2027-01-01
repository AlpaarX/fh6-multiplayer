#pragma once
#include "world/world_wire.h"
#include "trainer/environment_native.h"
#include "world/world_spawn_gate.h"
#include "world/world_ai_cleanup.h"

/* Lives in the route's separate RW control page. Only requested/stop are
 * written by the helper; native callbacks own all remaining mutable fields. */
typedef struct {
    uint32_t enabled;
    volatile uint32_t requested,stop;
    uint32_t status,actual_flags;
    WorldSpawnGate gate;
    WorldAiCleanup cleanup;
    TrainerEnvironmentNative trainer;
} WorldNativeState;

static inline void world_native_tick(WorldNativeState *s,int paused,int lease_valid)
{
    if(!s->enabled)return;
    trainer_environment_tick(&s->trainer,s->stop,paused,lease_valid);
    if(paused)return;
    int disable=s->requested && !s->stop && lease_valid;
    s->gate.requested=disable;
    world_spawn_gate_tick(&s->gate,0,lease_valid);
    if(s->gate.status==WORLD_GATE_APPLIED && disable) {
        world_ai_cleanup_tick(&s->cleanup,0,1);
        if(s->cleanup.error || s->cleanup.state!=2) { s->status=WORLD_FAILED;return; }
        s->actual_flags=WORLD_DISABLE_AI;s->status=WORLD_APPLIED;
    } else if(!s->gate.owned && (s->gate.status==WORLD_GATE_RESTORED || !disable)) {
        s->cleanup.state=0;s->cleanup.error=0;
        s->actual_flags=0;s->status=s->gate.error ? WORLD_FAILED:WORLD_APPLIED;
    } else s->status=s->gate.error ? WORLD_FAILED:WORLD_PENDING;
}
