#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "world_spawn_gate.h"
#include "../src/world/world_native.h"
#include "native_world_gate_hash_fixture.h"
typedef struct Node { struct Node *next,*previous; uint32_t hash,pad; } Node;
typedef struct { uint64_t vt,unused; Node *head; uint64_t size; Node sentinel,nodes[8]; } Gate;
static _Alignas(16) unsigned char owner[0x1b0];
static Gate gates[2];
static unsigned adds,removes,fail_second;
static _Alignas(16) unsigned char population[0x150],festival_settings[8],traffic_settings[8];
static unsigned native_clears;
static void WORLD_GATE_ABI clear_ai(void *p)
{ assert(p==population);++native_clears; }
static void WORLD_GATE_ABI add(void *raw,const WorldGateString *key)
{
    Gate *g=raw;
    ++adds;
    if (fail_second && g==&gates[1]) return;
    assert(g->size<8);
    Node *n=&g->nodes[g->size++];
    n->hash=world_gate_hash(key); n->next=g->head; n->previous=g->head->previous;
    n->previous->next=n; g->head->previous=n;
}
static void WORLD_GATE_ABI remove_key(void *raw,const WorldGateString *key)
{
    Gate *g=raw; uint32_t hash=world_gate_hash(key); ++removes;
    for (Node *n=g->head->next;n!=g->head;n=n->next) if (n->hash==hash) {
        n->next->previous=n->previous; n->previous->next=n->next; --g->size; return;
    }
}
static WorldSpawnGate setup(void)
{
    memset(owner,0,sizeof(owner)); memset(gates,0,sizeof(gates));
    adds=removes=fail_second=0;
    *(uint64_t *)owner=123;
    for (unsigned i=0;i<2;i++) {
        gates[i].vt=456; gates[i].head=&gates[i].sentinel;
        gates[i].sentinel.next=gates[i].sentinel.previous=gates[i].head;
        *(void **)(owner+0x1a0+i*8)=&gates[i];
    }
    WorldSpawnGate s={.api={.owner=owner,.gates={gates,gates+1},.owner_vtable=123,
        .gate_vtable=456,.block=add,.unblock=remove_key},
        .key={.text="FH6MP_12345678",.length=14,.capacity=15},.requested=1};
    return s;
}
int main(void)
{
    WorldSpawnGate s=setup();
    void *code=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(code!=MAP_FAILED);
    /* Leave readable prefix space for UBSan's indirect-call metadata check. */
    void *entry=(unsigned char *)code+32;
    memcpy(entry,native_gate_hash_code,sizeof(native_gate_hash_code));
    assert(!mprotect(code,4096,PROT_READ|PROT_EXEC));
    typedef uint32_t *(WORLD_GATE_ABI *NativeHash)(uint32_t *,const WorldGateString *);
    uint32_t native_hash=0;
    assert(((NativeHash)entry)(&native_hash,&s.key)==&native_hash);
    assert(native_hash==world_gate_hash(&s.key));
    assert(!munmap(code,4096));
    world_spawn_gate_tick(&s,1,1); assert(!adds && !s.owned);
    world_spawn_gate_tick(&s,0,1); assert(s.status==WORLD_GATE_APPLIED && s.owned==3 && adds==2);
    world_spawn_gate_tick(&s,0,1); assert(adds==2);
    s.requested=0; world_spawn_gate_tick(&s,1,1); assert(s.owned==3 && !removes);
    world_spawn_gate_tick(&s,0,1); assert(s.status==WORLD_GATE_RESTORED && !s.owned && removes==2);
    s=setup(); WorldGateString foreign={.text="game_blocker",.length=12,.capacity=15};
    add(gates,&foreign); add(gates+1,&foreign);
    world_spawn_gate_tick(&s,0,1); assert(s.status==WORLD_GATE_APPLIED && gates[0].size==2);
    world_spawn_gate_tick(&s,0,0); assert(!s.owned && gates[0].size==1 && gates[1].size==1);
    assert(world_gate_contains(gates,world_gate_hash(&foreign))==1);
    s=setup(); add(gates,&s.key); unsigned before=adds;
    world_spawn_gate_tick(&s,0,1); assert(s.error==2 && !s.owned && adds==before && !removes);
    s=setup(); fail_second=1;
    world_spawn_gate_tick(&s,0,1); assert(s.error==3 && !s.owned && gates[0].size==0 && gates[1].size==0);
    s=setup(); *(uint64_t *)owner=999;
    world_spawn_gate_tick(&s,0,1); assert(s.error==1 && !s.owned && !adds);
    s=setup(); gates[0].size=129;
    world_spawn_gate_tick(&s,0,1); assert(s.error==2 && !adds);
    s=setup();memset(population,0,sizeof(population));
    *(uint64_t *)population=100;*(uint64_t *)festival_settings=101;*(uint64_t *)traffic_settings=102;
    *(void **)(population+0x120)=festival_settings;*(void **)(population+0x128)=traffic_settings;
    WorldNativeState runtime={.enabled=1,.requested=1,.gate=s,.cleanup={.owner=population,
        .festival=festival_settings,.traffic=traffic_settings,.owner_vtable=100,.festival_vtable=101,
        .traffic_vtable=102,.clear_traffic=clear_ai,.clear_festival=clear_ai}};
    world_native_tick(&runtime,0,1);assert(runtime.status==WORLD_APPLIED && runtime.actual_flags==WORLD_DISABLE_AI && native_clears==2);
    world_native_tick(&runtime,0,1);assert(native_clears==2);
    runtime.requested=0;world_native_tick(&runtime,1,1);assert(runtime.gate.owned==3);
    world_native_tick(&runtime,0,1);assert(!runtime.gate.owned && !runtime.actual_flags && runtime.cleanup.state==0);
    runtime.requested=1;world_native_tick(&runtime,0,1);assert(runtime.gate.owned==3 && native_clears==4);
    world_native_tick(&runtime,0,0);assert(!runtime.gate.owned && !runtime.actual_flags);
    puts("WORLD_SPAWN_GATE_GUARDS=PASS (native container operations mocked)");
}
