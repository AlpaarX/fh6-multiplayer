#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "trainer/independent_native.h"
#include "build/trainer_independent.h"
typedef struct Node { struct Node *next,*previous;uint32_t hash,pad; } Node;
typedef struct { uint64_t vt,pad;Node *head;uint64_t count;Node sentinel,nodes[8]; } Gate;
static _Alignas(16) unsigned char app[0x200],manager[0x80],owner[0x1b0],population[0x150],festival[8],traffic[8];
static _Alignas(16) unsigned char controller[0x100],shared[0x30],car[0x7750],physics[0x600];
static Gate gates[2];static uint64_t registry;
static unsigned moves,clears;
static unsigned callback_calls;
static uint64_t TRAINER_ABI original_update(void *object,float dt)
{ assert(object==owner && dt==.25f);++callback_calls;return UINT64_C(0x1234567812345678); }
static void WORLD_GATE_ABI add(void *raw,const WorldGateString *key)
{
    Gate *g=raw;Node *node=NULL;
    for(unsigned i=0;i<8;i++)if(!g->nodes[i].next) { node=&g->nodes[i];break; }
    assert(node);node->hash=world_gate_hash(key);node->next=g->head;node->previous=g->head->previous;
    node->previous->next=node;g->head->previous=node;++g->count;
}
static void WORLD_GATE_ABI remove_key(void *raw,const WorldGateString *key)
{
    Gate *g=raw;uint32_t hash=world_gate_hash(key);
    for(Node *n=g->head->next;n!=g->head;n=n->next)if(n->hash==hash) {
        n->next->previous=n->previous;n->previous->next=n->next;n->next=n->previous=NULL;--g->count;return;
    }
}
static void WORLD_GATE_ABI clear(void *p) { assert(p==population);++clears; }
static void TRAINER_ABI move(void *p,const float *v) { assert(p==physics && !((uintptr_t)v&15));++moves; }
static TrainerIndependentNative setup(void)
{
    *(void **)(app+0x1d0)=manager;registry=(uintptr_t)owner;
    for(unsigned i=0;i<2;i++) {
        gates[i].vt=456;gates[i].head=&gates[i].sentinel;gates[i].sentinel.next=gates[i].sentinel.previous=gates[i].head;
        *(void **)(owner+0x1a0+i*8)=&gates[i];
    }
    *(uint64_t *)population=111;*(uint64_t *)festival=222;*(uint64_t *)traffic=333;
    *(void **)(population+0x120)=festival;*(void **)(population+0x128)=traffic;
    TrainerIndependentNative s={.app=(uintptr_t)app,.deadline=UINT64_MAX,.gate_slot=(uintptr_t)&registry};
    s.gate=(WorldSpawnGate){.api={.owner=owner,.gates={gates,gates+1},.gate_vtable=456,.block=add,.unblock=remove_key},
        .key={.text="trainer_only",.length=12,.capacity=15}};
    s.cleanup=(WorldAiCleanup){.owner=population,.festival=festival,.traffic=traffic,.owner_vtable=111,.festival_vtable=222,.traffic_vtable=333,.clear_traffic=clear,.clear_festival=clear};
    s.position=s.orientation=s.angular=s.linear=move;return s;
}
int main(void)
{
    TrainerIndependentNative s=setup();WorldGateString foreign={.text="other_tool",.length=10,.capacity=15};
    add(gates,&foreign);add(gates+1,&foreign);
    *(uint64_t *)owner=123;s.pending.serial=1;s.pending.npcs=1;trainer_independent_native_tick(&s);
    assert(s.ack==1 && s.gate.owned==3 && clears==2 && gates[0].count==2);
    *(uint64_t *)owner=789;trainer_independent_native_tick(&s);assert(!s.gate.error && gates[0].count==2 && clears==2);
    s.pending.serial=2;s.pending.npcs=0;trainer_independent_native_tick(&s);
    assert(!s.gate.owned && gates[0].count==1 && gates[1].count==1);
    assert(world_gate_contains(gates,world_gate_hash(&foreign))==1 && *(uint64_t *)owner==789);
    *(void **)(controller+0xf0)=shared;*(void **)(shared+0x28)=car;*(void **)(car+0x7740)=physics;
    *(uint64_t *)car=555;*(uint64_t *)physics=666;
    s.pending=(TrainerIndependentRequest){.serial=3,.air=1,.controller=(uintptr_t)controller,.shared=(uintptr_t)shared,
        .car=(uintptr_t)car,.physics=(uintptr_t)physics,.car_vt=555,.physics_vt=666};
    trainer_independent_native_tick(&s);assert(moves==4 && !s.error);
    manager[0x38]=1;trainer_independent_native_tick(&s);assert(moves==4);manager[0x38]=0;
    *(void **)(shared+0x28)=NULL;trainer_independent_native_tick(&s);assert(moves==4 && s.error && !s.latched.air);
    *(void **)(shared+0x28)=car;s.pending.serial=4;trainer_independent_native_tick(&s);assert(moves==8 && !s.error && s.air_frames==2);
    s.stop=1;trainer_independent_native_tick(&s);assert(s.stopped && gates[0].count==1 && *(uint64_t *)owner==789);
    unsigned char *mapping=mmap(NULL,32768,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(mapping!=MAP_FAILED);
    unsigned char *code=mapping+32;memcpy(code,trainer_independent_bytes,sizeof(trainer_independent_bytes));
    *(uint64_t *)(code+TRAINER_INDEPENDENT_RESUME)=(uintptr_t)original_update;
    TrainerIndependentNative *native=(void *)(code+TRAINER_INDEPENDENT_CONTROL);
    *native=(TrainerIndependentNative){.app=(uintptr_t)app,.deadline=UINT64_MAX};
    assert(!mprotect(mapping,8192,PROT_READ|PROT_EXEC));
    typedef uint64_t (TRAINER_ABI *Callback)(void *,float);
    assert(((Callback)code)(owner,.25f)==UINT64_C(0x1234567812345678));
    assert(callback_calls==1 && native->frames==1 && !*(uint32_t *)(code+TRAINER_INDEPENDENT_ACTIVE));
    assert(!munmap(mapping,32768));
    puts("TRAINER_PRIVATE_RELOCATED_CALLBACK_ORIGINAL_ARGS_RETURN_AND_QUIESCENCE=PASS");
    puts("TRAINER_PRIVATE_FOREIGN_VTABLE_AND_BLOCKER_PRESERVATION_AIR_IDENTITY_PAUSE_STOP=PASS");return 0;
}
