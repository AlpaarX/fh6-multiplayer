#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "world_unload_probe.h"
static _Alignas(16) unsigned char owner[0x150], festival[0x30], traffic[0x30];
static unsigned traffic_calls, festival_calls;
static void __attribute__((ms_abi)) clear_traffic(void *p)
{ assert(p==owner); ++traffic_calls; }
static void __attribute__((ms_abi)) clear_festival(void *p)
{ assert(p==owner); assert(traffic_calls==1); ++festival_calls; }
static WorldUnloadProbe setup(void)
{
    memset(owner,0,sizeof(owner)); memset(festival,0,sizeof(festival)); memset(traffic,0,sizeof(traffic));
    *(uint64_t *)owner=1; *(uint64_t *)festival=2; *(uint64_t *)traffic=3;
    *(void **)(owner+0x120)=festival; *(void **)(owner+0x128)=traffic;
    traffic_calls=festival_calls=0;
    return (WorldUnloadProbe){.owner=owner,.festival=festival,.traffic=traffic,
        .owner_vtable=1,.festival_vtable=2,.traffic_vtable=3,
        .clear_traffic=clear_traffic,.clear_festival=clear_festival};
}
int main(void)
{
    WorldUnloadProbe p=setup(); world_unload_probe_tick(&p,1,1);
    assert(!p.state && !traffic_calls && !festival_calls);
    world_unload_probe_tick(&p,0,0);
    assert(!p.state && !traffic_calls);
    world_unload_probe_tick(&p,0,1);
    assert(p.state==2 && traffic_calls==1 && festival_calls==1);
    world_unload_probe_tick(&p,0,1); assert(traffic_calls==1 && festival_calls==1);
    p=setup(); *(void **)(owner+0x128)=0; world_unload_probe_tick(&p,0,1);
    assert(p.state==3 && p.error==1 && !traffic_calls && !festival_calls);
    p=setup(); *(uint64_t *)festival=4; world_unload_probe_tick(&p,0,1);
    assert(p.state==3 && !traffic_calls && !festival_calls);
    puts("WORLD_UNLOAD_PROBE_GUARDS=PASS (native unload implementation not simulated)");
}
