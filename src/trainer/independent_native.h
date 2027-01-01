#pragma once
#include "trainer/environment_native.h"
#include "world/world_spawn_gate.h"
#include "world/world_ai_cleanup.h"
typedef void (__attribute__((ms_abi)) *TrainerMove)(void *,const float *);
typedef struct {
    uint32_t serial,air,npcs,reserved;
    uint64_t controller,shared,car,physics,physics_vt,car_vt;
    _Alignas(16) float position[4],basis[12];
} TrainerIndependentRequest;
typedef struct {
    uint64_t app,deadline;
    uint32_t stop,ack,stopped,error;
    uint64_t frames,gate_slot,air_frames;
    TrainerIndependentRequest pending,latched;
    TrainerMove position,orientation,linear,angular;
    WorldSpawnGate gate;
    WorldAiCleanup cleanup;
    TrainerEnvironmentNative environment;
} TrainerIndependentNative;
static inline uint64_t trainer_independent_tsc(void)
{ unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));return ((uint64_t)hi<<32)|lo; }
/* Bind the spawn gates to their registry owner and two exact gate objects.
 * A different tool may legitimately shadow the owner's vtable. Never own or
 * replace that table, and never remove another tool's named blocker. */
static inline int trainer_independent_gates(TrainerIndependentNative *s)
{
    WorldSpawnGate *g=&s->gate;WorldSpawnGateApi *a=&g->api;
    return s->gate_slot && *(uint64_t *)(uintptr_t)s->gate_slot==(uintptr_t)a->owner &&
        a->owner && a->gates[0] && a->gates[1] && a->block && a->unblock &&
        world_gate_q(a->owner,0x1a0)==(uintptr_t)a->gates[0] &&
        world_gate_q(a->owner,0x1a8)==(uintptr_t)a->gates[1] &&
        world_gate_q(a->gates[0],0)==a->gate_vtable && world_gate_q(a->gates[1],0)==a->gate_vtable;
}
static inline void trainer_independent_gate_tick(TrainerIndependentNative *s,int enable)
{
    WorldSpawnGate *g=&s->gate;
    if(!enable && !g->owned)return;
    if(!trainer_independent_gates(s)) { g->error=1;return; }
    uint32_t hash=world_gate_hash(&g->key);
    if(enable && !g->owned)for(unsigned i=0;i<2;i++)if(world_gate_contains(g->api.gates[i],hash)!=0) { g->error=2;return; }
    for(unsigned i=0;i<2;i++) {
        unsigned bit=1u<<i;
        if(enable && !(g->owned&bit)) { g->owned|=bit;g->api.block(g->api.gates[i],&g->key); }
        if(!enable && (g->owned&bit)) {
            if(world_gate_contains(g->api.gates[i],hash)==1)g->api.unblock(g->api.gates[i],&g->key);
            if(world_gate_contains(g->api.gates[i],hash)==0)g->owned&=~bit;
        }
    }
    if(enable && g->owned==3)world_ai_cleanup_tick(&s->cleanup,0,1);
    if(!enable && !g->owned)s->cleanup.state=0;
}
static inline void trainer_independent_native_tick(TrainerIndependentNative *s)
{
    ++s->frames;
    uint64_t manager=*(uint64_t *)(uintptr_t)(s->app+0x1d0);
    int paused=!manager || *(unsigned char *)(uintptr_t)(manager+0x38);
    int lease=s->deadline && trainer_independent_tsc()<s->deadline;
    trainer_environment_tick(&s->environment,s->stop,paused,lease);
    if(s->pending.serial!=s->ack) { s->latched=s->pending;s->error=0;s->ack=s->latched.serial; }
    if(!paused)trainer_independent_gate_tick(s,!s->stop && lease && s->latched.npcs);
    TrainerIndependentRequest *r=&s->latched;
    if(!s->stop && lease && !paused && r->air) {
        if(!r->controller || !r->shared || !r->car || !r->physics ||
           *(uint64_t *)(uintptr_t)(r->controller+0xf0)!=r->shared ||
           *(uint64_t *)(uintptr_t)(r->shared+0x28)!=r->car ||
           *(uint64_t *)(uintptr_t)r->car!=r->car_vt ||
           *(uint64_t *)(uintptr_t)(r->car+0x7740)!=r->physics ||
           *(uint64_t *)(uintptr_t)r->physics!=r->physics_vt) { s->error=1;r->air=0; }
        else {
            _Alignas(16) const float zero[4]={0};void *physics=(void *)(uintptr_t)r->physics;
            s->orientation(physics,r->basis);s->linear(physics,zero);s->angular(physics,zero);s->position(physics,r->position);++s->air_frames;
        }
    }
    if((s->stop || !lease) && !s->gate.owned &&
       (!s->environment.enabled || s->environment.stopped || (!s->environment.clock_owned && !s->environment.weather_owned)))s->stopped=1;
}
