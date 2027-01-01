#define _GNU_SOURCE
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <asm/prctl.h>
#include "vehicles/spawn_command.h"
#include "build/module_hook.h"
static _Alignas(16) unsigned char app[0x200],manager[0x80],simulation[0xe0],owner[0x9500],info[0x310],physics[0x590],teb[0x80];
static uintptr_t owner_vt[4],module[1],members[1],vector[3],physics_vt;
static unsigned placements,retains,releases,original_calls;
static unsigned char *mapping;
static SpawnCommand *command;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static int block_apply,entered,release_apply;
static uint64_t SPAWN_ABI original(void *object,float dt)
{ assert(object==module && dt==.25f);++original_calls;return UINT64_C(0x1234567812345678); }
static void SPAWN_ABI retain(void *object) { assert(object==owner);++retains; }
static void SPAWN_ABI release(void *object) { assert(object==owner);++releases; }
static void SPAWN_ABI apply(void *object,const float *position,const float *basis)
{
    assert(object==owner && !((uintptr_t)position&15) && !((uintptr_t)basis&15));
    assert(command->join_spawn.state==2 && retains==releases+1 && original_calls>placements);
    assert(*(uint32_t *)(mapping+MODULE_ACTIVE)==1);
    assert(position[0]==10 && position[1]==100 && position[2]==20 && basis[0]==1);
    pthread_mutex_lock(&lock);
    if(block_apply) { entered=1;pthread_cond_broadcast(&changed);while(!release_apply)pthread_cond_wait(&changed,&lock); }
    pthread_mutex_unlock(&lock);++placements;
}
static void *SPAWN_ABI forbidden(uint64_t size) { (void)size;assert(!"remote allocation is forbidden");return NULL; }
static void queue(uint64_t ticket)
{
    command->cancel=0;command->deadline=UINT64_MAX;
    command->join_spawn=(NativeJoinSpawn){.state=1,.owner=(uintptr_t)owner,.physics=(uintptr_t)physics+0x570,
        .info=(uintptr_t)info,.generation=42,.apply=apply,.position={10,100,20,0},
        .basis={1,0,0,0,0,1,0,0,0,0,1,0},.ticket=ticket,.host_stream=17};
}
static void pulse(void)
{
    typedef uint64_t (SPAWN_ABI *Callback)(void *,float);
    assert(((Callback)mapping)(module,.25f)==UINT64_C(0x1234567812345678));
}
static void *worker(void *unused)
{
    (void)unused;unsigned char worker_teb[0x80]={0};*(uint64_t *)(worker_teb+0x48)=99;
    assert(!syscall(SYS_arch_prctl,ARCH_SET_GS,worker_teb));pulse();return NULL;
}
int main(void)
{
    unsigned long old_gs=0;assert(!syscall(SYS_arch_prctl,ARCH_GET_GS,&old_gs));
    *(uint64_t *)(teb+0x48)=42;assert(!syscall(SYS_arch_prctl,ARCH_SET_GS,teb));
    mapping=mmap(NULL,32768,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(mapping!=MAP_FAILED);
    memcpy(mapping,module_hook_bytes,sizeof(module_hook_bytes));*(uintptr_t *)(mapping+MODULE_RESUME)=(uintptr_t)original;
    uintptr_t *clone=(void *)(mapping+6144+8);clone[7]=(uintptr_t)mapping;module[0]=(uintptr_t)clone;
    *(void **)(app+0x1d0)=manager;*(void **)(manager+0x20)=simulation;
    *(uint64_t *)simulation=123;*(void **)(simulation+0xd0)=vector;
    members[0]=(uintptr_t)owner;vector[0]=(uintptr_t)members;vector[1]=vector[2]=(uintptr_t)(members+1);
    owner_vt[2]=(uintptr_t)retain;owner_vt[3]=(uintptr_t)release;*(void **)owner=owner_vt;
    *(void **)(owner+0x9450)=simulation;*(void **)(owner+0x7740)=physics+0x570;
    *(void **)(owner+0x2d8)=info;*(void **)(owner+0x2e0)=info;*(uint32_t *)(info+0x308)=42;owner[0x9361]=1;
    *(void **)(physics+0x570)=&physics_vt;
    command=(void *)(mapping+MODULE_CONTEXT);
    *command=(SpawnCommand){.magic=SPAWN_MAGIC,.app=(uintptr_t)app,.simulation=(uintptr_t)simulation,.simulation_vt=123,
        .vehicle_vt=(uintptr_t)owner_vt,.physics_vt=(uintptr_t)&physics_vt,.car_module=(uintptr_t)module,
        .car_module_vt=(uintptr_t)clone,.state=SP_LOCAL_ONLY,.allocate=forbidden,.deadline=UINT64_MAX};
    assert(!mprotect(mapping,4096,PROT_READ|PROT_EXEC));assert(!mprotect(mapping+8192,20480,PROT_READ|PROT_EXEC));
    queue(1);pulse();assert(command->join_spawn.state==3 && !command->join_spawn.error && placements==1);
    assert(command->state==SP_LOCAL_ONLY && !command->car && !command->request && !command->module_create && !command->remote_api);
    assert(command->thread_id==42 && retains==1 && releases==1 && !*(uint32_t *)(mapping+MODULE_ACTIVE));
    pulse();assert(placements==1); /* Same completed request cannot run twice. */
    queue(2);manager[0x38]=1;pulse();assert(command->join_spawn.state==1 && placements==1);
    manager[0x38]=0;pulse();assert(command->join_spawn.state==3 && placements==2);
    queue(3);*(uint32_t *)(info+0x308)=43;pulse();assert(command->join_spawn.state==4 && placements==2);*(uint32_t *)(info+0x308)=42;
    queue(4);vector[1]=vector[0];pulse();assert(command->join_spawn.state==4 && placements==2);vector[1]=vector[2];
    queue(5);*(void **)(manager+0x20)=NULL;pulse();assert(command->join_spawn.state==4 && placements==2);*(void **)(manager+0x20)=simulation;
    queue(6);command->join_spawn.basis[0]=0;pulse();assert(command->join_spawn.state==4 && placements==2);
    queue(7);command->join_spawn.position[0]=0.0f/0.0f;pulse();assert(command->join_spawn.state==4 && placements==2);
    queue(8);command->cancel=1;pulse();assert(command->join_spawn.state==4 && command->join_spawn.error==2 && placements==2);
    queue(9);command->deadline=1;pulse();assert(command->join_spawn.state==4 && command->join_spawn.error==2 && placements==2);
    queue(10);block_apply=1;entered=release_apply=0;pthread_t thread;assert(!pthread_create(&thread,NULL,worker,NULL));
    pthread_mutex_lock(&lock);while(!entered)pthread_cond_wait(&changed,&lock);
    assert(command->join_spawn.state==2 && retains==releases+1 && *(uint32_t *)(mapping+MODULE_ACTIVE)==1);
    command->cancel=1;release_apply=1;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&lock);assert(!pthread_join(thread,NULL));
    assert(command->join_spawn.state==3 && placements==3 && retains==releases && !*(uint32_t *)(mapping+MODULE_ACTIVE));
    assert(command->state==SP_LOCAL_ONLY && !command->car && !command->request && !command->remote_api);
    assert(!syscall(SYS_arch_prctl,ARCH_SET_GS,old_gs));assert(!munmap(mapping,32768));
    puts("SOLO_SPAWN_RELOCATED_FIXTURE=PASS context_forwarded no_remote_car idempotent pause stale_generation membership scene transform cancel lease claimed_drain retained_refs");return 0;
}
