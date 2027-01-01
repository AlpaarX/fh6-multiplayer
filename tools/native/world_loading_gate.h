/* EXPERIMENTAL loading control only: live probes did not disable all AI.
 * Kept as a diagnostic, not the server NPC-disable backend.
 * Build-specific traffic loading gate. Native setter 45f98b0 stores one byte.
 * The game copies that byte into frame input bit 497:20. No code patch/call,
 * car pointer from the network, forced unload, or database modification. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef int (*WorldRead)(void *,uint64_t,void *,size_t);
typedef int (*WorldWrite)(void *,uint64_t,const void *,size_t);
typedef struct { void *context;WorldRead read;WorldWrite write;uint64_t base; } WorldMemory;
typedef struct { uint64_t owner,field;unsigned char original,written;int active; } WorldNative;
static int world_pointer(const WorldMemory *m,uint64_t address,uint64_t *value)
{
    return m->read(m->context,address,value,8) && *value>=0x10000 && *value<0x800000000000ULL && !(*value&7);
}
static int world_bytes(const WorldMemory *m,uint64_t address,const unsigned char *expected,size_t bytes)
{
    unsigned char actual[16];return bytes<=sizeof(actual) && m->read(m->context,address,actual,bytes) && !memcmp(actual,expected,bytes);
}
static int world_native_resolve(const WorldMemory *m,uint64_t *owner,unsigned char *enabled)
{
    static const unsigned char getter[]={0x48,0x8b,0x81,0x28,0x01,0,0,0xc3};
    static const unsigned char setter[]={0x88,0x91,0x83,0x44,0,0,0xc3};
    uint64_t app=0,manager=0,simulation=0,proxy=0,actual=0,vt=0,fn=0;
    if(!m || !m->base || !m->read ||
       !world_bytes(m,m->base+0x9a7170,getter,sizeof(getter)) ||
       !world_bytes(m,m->base+0x45f98b0,setter,sizeof(setter)) ||
       !world_pointer(m,m->base+0xa82a8c0,&app) || !world_pointer(m,app+0x1d0,&manager) ||
       !world_pointer(m,manager+0x128,&simulation) || !world_pointer(m,simulation,&vt) || vt!=m->base+0x64b0cf0 ||
       !world_pointer(m,simulation+0x200,&proxy) || !world_pointer(m,proxy,&vt) || vt!=m->base+0x6b91188 ||
       !world_pointer(m,vt+0x440,&fn) || fn!=m->base+0x2a4f020 ||
       !world_pointer(m,proxy+0x20,&actual) || !world_pointer(m,actual,&vt) || vt!=m->base+0x6eba918 ||
       !world_pointer(m,vt+0x440,&fn) || fn!=m->base+0x45f98b0 ||
       !m->read(m->context,actual+0x4483,enabled,1) || *enabled>1)return 0;
    *owner=actual;return 1;
}
/* Returns 1 applied, 0 refused. Preserve the pre-session value, including 0. */
static int world_native_disable(const WorldMemory *m,WorldNative *state)
{
    uint64_t owner=0;unsigned char value=0;
    if(!m->write || !world_native_resolve(m,&owner,&value))return 0;
    if(state->active) {
        if(state->owner!=owner || state->field!=owner+0x4483 || value!=state->written)return 0;
        return 1;
    }
    WorldNative staged={.owner=owner,.field=owner+0x4483,.original=value,.written=0,.active=1};
    if(value && !m->write(m->context,staged.field,&staged.written,1))return 0;
    /* Retain restoration information even when a readback fails. */
    *state=staged;
    return m->read(m->context,staged.field,&value,1) && value==0;
}
/* Never restore through a stale world pointer or overwrite a new game value. */
static int world_native_restore(const WorldMemory *m,WorldNative *state)
{
    uint64_t owner=0;unsigned char value=0;
    if(!state->active)return 1;
    if(!m->write || !world_native_resolve(m,&owner,&value) || owner!=state->owner || state->field!=owner+0x4483)return 0;
    if(value!=state->written && value!=state->original)return 0;
    if(value!=state->original && !m->write(m->context,state->field,&state->original,1))return 0;
    if(!m->read(m->context,state->field,&value,1) || value!=state->original)return 0;
    *state=(WorldNative){0};return 1;
}
