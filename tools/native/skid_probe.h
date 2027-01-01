#pragma once
/* Diagnostic only: replay eight captured payloads on the already registered
 * LOCAL car. No new physics registration, car, object, or retained helper
 * callback is created. The native producer copies every payload before return. */
#include "vehicles/spawn_command.h"
#include "world/skid_marks.h"
typedef void (SPAWN_ABI *SkidProbeSubmit)(void *,const NativeSkidCommand *);
typedef void (SPAWN_ABI *SkidProbeStop)(void *,uint32_t,unsigned char,uint32_t);
typedef struct {
    uint32_t enabled;volatile uint32_t phase;
    uint32_t error,submitted,stopped,reserved;
    void *manager;uint64_t manager_vtable,producer_vtable;
    SkidProbeSubmit submit;SkidProbeStop stop;
    NativeSkidCommand commands[8];
} SkidProbe;

static inline int skid_probe_payload_valid(const NativeSkidCommand *c)
{
    SkidGeometry g={0};g.color=c->color;g.material=c->material;g.layer=c->layer;g.tilt=c->tilt;
    if(c->wheel>=4 || c->reset>1)return 0;
    for(unsigned i=0;i<3;i++) {
        g.edges[0][i]=c->edges[0][i];g.edges[1][i]=c->edges[1][i];
        g.normal[i]=c->normal[i];g.center[i]=c->center[i];g.tangent[i]=c->tangent[i];
    }
    return skid_geometry_valid(&g);
}
static inline void skid_probe_tick(SpawnCommand *c,SkidProbe *s,int paused,int lease_valid)
{
    if(!s->enabled || s->phase || paused)return;
    unsigned error=1;
    if(!lease_valid || c->cancel || !s->manager || !s->submit || !s->stop)goto refused;
    error=2;
    if(*(uint64_t *)s->manager!=s->manager_vtable ||
       *(uint64_t *)((unsigned char *)s->manager+0x156540)!=s->producer_vtable)goto refused;
    error=3;
    void *owner=(void *)(uintptr_t)c->source_owner;
    if(!owner || *(uint64_t *)owner!=c->vehicle_vt ||
       *(uint64_t *)((unsigned char *)owner+0x9450)!=c->simulation)goto refused;
    void *physics=*(void **)((unsigned char *)owner+0x7740);
    if(!physics || *(uint64_t *)physics!=c->physics_vt)goto refused;
    unsigned slot=42,matches=0;
    for(unsigned i=0;i<42;i++)if(*(void **)((unsigned char *)s->manager+8+i*16)==physics) {
        slot=i;++matches;
    }
    error=4;if(matches!=1)goto refused;
    error=5;
    for(unsigned i=0;i<8;i++)if(!skid_probe_payload_valid(&s->commands[i]))goto refused;
    s->phase=1;
    void *producer=(unsigned char *)s->manager+0x156540;
    for(unsigned i=0;i<8;i++) {
        s->commands[i].slot=slot;
        s->submit(producer,&s->commands[i]);++s->submitted;
    }
    for(unsigned i=0;i<4;i++) { s->stop(producer,slot,(unsigned char)i,0);++s->stopped; }
    __atomic_store_n(&s->phase,3,__ATOMIC_RELEASE);return;
refused:
    s->error=error;__atomic_store_n(&s->phase,4,__ATOMIC_RELEASE);
}
