#pragma once
#include "vehicles/spawn_command.h"
#include "world/skid_wire.h"
typedef void (SPAWN_ABI *SkidRegister)(void *,void **,unsigned char);
typedef void (SPAWN_ABI *SkidUnregister)(void *,void **);
typedef void (SPAWN_ABI *SkidSubmit)(void *,const NativeSkidCommand *);
typedef void (SPAWN_ABI *SkidStop)(void *,uint32_t,unsigned char,uint32_t);
typedef struct {
    uint32_t enabled;volatile uint32_t stop,pending;
    uint32_t error,owned,slot,active;
    void **global,*manager,*physics;uint64_t manager_vtable,producer_vtable;
    SkidRegister add;SkidUnregister remove;SkidSubmit submit;SkidStop finish;
    uint64_t received_at,applied,submitted,stopped;
    SkidFrame frame;
} SkidNative;
static inline void skid_native_stop_trails(SkidNative *s)
{
    if(!s->owned || !s->active)return;
    for(unsigned i=0;i<4;i++)if(s->active&(1u<<i)) {
        s->finish((unsigned char *)s->manager+0x156540,s->slot,(unsigned char)i,0);++s->stopped;
    }
    s->active=0;
}
static inline int skid_native_profile_valid(SkidNative *s)
{
    return s->global && *s->global && *(uint64_t *)*s->global==s->manager_vtable &&
        *(uint64_t *)((unsigned char *)*s->global+0x156540)==s->producer_vtable &&
        (!s->owned || *s->global==s->manager);
}
static inline void skid_native_tick(SkidNative *s,void *physics,int ready,
                                    uint64_t now,uint64_t frequency,const float position[3])
{
    if(!s->enabled)return;
    if(!skid_native_profile_valid(s) || !s->add || !s->remove || !s->submit || !s->finish) {
        s->error=1;return; /* Keep an existing lease until native ownership can be checked. */
    }
    int fresh=frequency && s->received_at && now>=s->received_at && now-s->received_at<=frequency/2;
    if(s->stop || !ready || (s->owned && s->physics!=physics)) {
        if(s->owned) {
            skid_native_stop_trails(s);void *retained=s->physics;
            s->remove(s->manager,&retained);
            /* The native remove must have dropped the registration reference. */
            if(*(void **)((unsigned char *)s->manager+8+s->slot*16)==s->physics) { s->error=2;return; }
            s->owned=0;s->physics=0;s->manager=0;
        }
        __atomic_store_n(&s->pending,3,__ATOMIC_RELEASE);return;
    }
    if(!fresh)skid_native_stop_trails(s);
    uint32_t expected=1;
    if(!__atomic_compare_exchange_n(&s->pending,&expected,2,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return;
    if(!fresh || !physics || !skid_frame_valid(&s->frame))goto done;
    /* A late/stale point must never connect a trail across a teleport. */
    for(unsigned w=0;w<4;w++)if(s->frame.wheels[w].flags&SKID_POINT) {
        const float *center=s->frame.wheels[w].geometry.center;float distance=0;
        for(unsigned i=0;i<3;i++)distance+=(center[i]-position[i])*(center[i]-position[i]);
        if(!(distance<=2500)) { skid_native_stop_trails(s);s->error=3;goto done; }
    }
    unsigned has_points=0;
    for(unsigned i=0;i<4;i++)has_points|=s->frame.wheels[i].flags&SKID_POINT;
    if(!s->owned && !has_points)goto done;
    if(!s->owned) {
        void *manager=*s->global;
        /* Never take over a registration created by the game or another owner. */
        for(unsigned i=0;i<42;i++)if(*(void **)((unsigned char *)manager+8+i*16)==physics) { s->error=4;goto done; }
        void *target=physics;s->add(manager,&target,0); /* Automatic local slip sampling stays disabled. */
        unsigned matches=0;
        for(unsigned i=0;i<42;i++)if(*(void **)((unsigned char *)manager+8+i*16)==physics) { s->slot=i;++matches; }
        if(matches!=1) { s->error=5;goto done; }
        s->manager=manager;s->physics=physics;s->owned=1;
    }
    for(unsigned w=0;w<4;w++) {
        const SkidWheelUpdate *update=&s->frame.wheels[w];unsigned bit=1u<<w;
        void *producer=(unsigned char *)s->manager+0x156540;
        if(update->flags&SKID_POINT) {
            NativeSkidCommand command;
            unsigned reset=!(s->active&bit) || (update->flags&SKID_RESET);
            if(reset && (update->flags&SKID_SEED)) {
                if(skid_native_command(&update->seed,s->slot,w,1,&command)) {
                    s->submit(producer,&command);++s->submitted;reset=0;
                }
            }
            if(!skid_native_command(&update->geometry,s->slot,w,!!reset,&command))continue;
            s->submit(producer,&command);++s->submitted;s->active|=bit;
        }
        if(update->flags&SKID_STOP) {
            s->finish(producer,s->slot,(unsigned char)w,0);++s->stopped;s->active&=~bit;
        }
    }
    ++s->applied;s->error=0;
done:
    __atomic_store_n(&s->pending,3,__ATOMIC_RELEASE);
}
