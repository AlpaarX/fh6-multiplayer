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
#include "skid_probe.h"
#include "skid_probe_mode.h"
#include "build/module_hook.h"
static unsigned char app[0x200],pause_manager[0x80],owner[0x9500],manager[0x156600];
static uint64_t physics=77,module;
static unsigned char *mapping;
static SpawnCommand *command;
static SkidProbe *probe;
static unsigned submits,stops,original_calls;
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static int hold_submit,entered,release_submit;
static uint64_t SPAWN_ABI original(void *object,float dt)
{ assert(object==&module && dt==.25f);++original_calls;return UINT64_C(0x123456789abcdef0); }
static void SPAWN_ABI submit(void *object,const NativeSkidCommand *payload)
{
    assert(object==manager+0x156540 && payload->slot==3 && payload->wheel<4);
    assert(!((uintptr_t)payload&15) && *(uint32_t *)(mapping+MODULE_ACTIVE)==1 && original_calls);
    pthread_mutex_lock(&mutex);
    if(hold_submit && !submits) { entered=1;pthread_cond_broadcast(&changed);while(!release_submit)pthread_cond_wait(&changed,&mutex); }
    pthread_mutex_unlock(&mutex);++submits;
}
static void SPAWN_ABI stop(void *object,uint32_t slot,unsigned char wheel,uint32_t flags)
{ assert(object==manager+0x156540 && slot==3 && wheel==stops && !flags);++stops; }
static void pulse(void)
{
    unsigned long saved=0;unsigned char teb[0x80]={0};*(uint64_t *)(teb+0x48)=42;
    assert(!syscall(SYS_arch_prctl,ARCH_GET_GS,&saved));assert(!syscall(SYS_arch_prctl,ARCH_SET_GS,teb));
    typedef uint64_t (SPAWN_ABI *Callback)(void *,float);
    assert(((Callback)mapping)(&module,.25f)==UINT64_C(0x123456789abcdef0));
    assert(!syscall(SYS_arch_prctl,ARCH_SET_GS,saved));
}
static void *worker(void *unused) { (void)unused;pulse();return NULL; }
int main(int argc,char **argv)
{
    assert(argc==2);
    assert(skid_probe_observe_command(L"probe.exe --module-observe"));
    assert(skid_probe_observe_command(L"\"Z:\\folder name\\probe.exe\"\t--module-observe  "));
    assert(skid_probe_observe_command(L"\"Z:\\--chat-off --stop-test --trainer\\probe.exe\" --module-observe"));
    const wchar_t *bad[]={L"",L" --module-observe",L"probe.exe",L"probe.exe --network",L"probe.exe --trainer",
        L"probe.exe --recover-idle",L"probe.exe --chat-off",L"probe.exe --module-observe --stop-test",
        L"probe.exe --module-observe-long",L"\"probe.exe --module-observe",L"\"probe.exe\"--module-observe"};
    for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);i++)assert(!skid_probe_observe_command(bad[i]));
    mapping=mmap(NULL,32768,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(mapping!=MAP_FAILED);
    memcpy(mapping,module_hook_bytes,sizeof(module_hook_bytes));*(uintptr_t *)(mapping+MODULE_RESUME)=(uintptr_t)original;
    command=(void *)(mapping+MODULE_CONTEXT);probe=(void *)(mapping+MODULE_SKID_PROBE);
    *(void **)(app+0x1d0)=pause_manager;*(uint64_t *)owner=11;*(uint64_t *)(owner+0x9450)=22;
    *(void **)(owner+0x7740)=&physics;*(uint64_t *)manager=33;*(uint64_t *)(manager+0x156540)=44;
    *(void **)(manager+8+3*16)=&physics;
    *command=(SpawnCommand){.magic=SPAWN_MAGIC,.app=(uintptr_t)app,.state=SP_IDLE,.source_owner=(uintptr_t)owner,
        .vehicle_vt=11,.physics_vt=77,.simulation=22,.deadline=UINT64_MAX};
    SkidProbe fresh={.enabled=1,.manager=manager,.manager_vtable=33,.producer_vtable=44,.submit=submit,.stop=stop};
    FILE *f=fopen(argv[1],"rb");assert(f);float atlas[8];assert(fread(atlas,sizeof(atlas),1,f)==1);
    for(unsigned i=0;i<4;i++) {
        SkidTrailRecord record;SkidVertex vertices[2];SkidGeometry geometry;
        assert(fread(&record,sizeof(record),1,f)==1 && fread(vertices,sizeof(vertices),1,f)==1);
        assert(skid_geometry_decode(&record,vertices,atlas,&geometry));
        assert(skid_native_command(&geometry,17,i,1,&fresh.commands[i]));fresh.commands[i+4]=fresh.commands[i];
    }
    fclose(f);*probe=fresh;
    assert(!mprotect(mapping,4096,PROT_READ|PROT_EXEC));assert(!mprotect(mapping+8192,20480,PROT_READ|PROT_EXEC));
    pause_manager[0x38]=1;pulse();assert(!probe->phase && !submits);pause_manager[0x38]=0;
    command->app=0;pulse();assert(!probe->phase && !submits);command->app=(uintptr_t)app;
    command->cancel=1;pulse();assert(probe->phase==4 && probe->error==1 && !submits);command->cancel=0;
    *probe=fresh;command->deadline=1;pulse();assert(probe->phase==4 && !submits);command->deadline=UINT64_MAX;
    *probe=fresh;*(uint64_t *)manager=0;pulse();assert(probe->phase==4 && probe->error==2);*(uint64_t *)manager=33;
    *probe=fresh;*(uint64_t *)owner=0;pulse();assert(probe->phase==4 && probe->error==3);*(uint64_t *)owner=11;
    *probe=fresh;*(void **)(manager+8+4*16)=&physics;pulse();assert(probe->phase==4 && probe->error==4);*(void **)(manager+8+4*16)=NULL;
    *probe=fresh;probe->commands[7].material=4;pulse();assert(probe->phase==4 && probe->error==5 && !submits && !stops);
    *probe=fresh;hold_submit=1;pthread_t thread;assert(!pthread_create(&thread,NULL,worker,NULL));
    pthread_mutex_lock(&mutex);while(!entered)pthread_cond_wait(&changed,&mutex);
    assert(probe->phase==1 && *(uint32_t *)(mapping+MODULE_ACTIVE)==1);command->cancel=1;
    release_submit=1;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&mutex);assert(!pthread_join(thread,NULL));
    assert(probe->phase==3 && probe->submitted==8 && probe->stopped==4 && submits==8 && stops==4);
    assert(!*(uint32_t *)(mapping+MODULE_ACTIVE) && !command->car && !command->request && command->thread_id==42);
    pulse();assert(submits==8 && stops==4 && !*(uint32_t *)(mapping+MODULE_ACTIVE));
    assert(!munmap(mapping,32768));puts("SKID_PROBE_RELOCATED_CALLBACK=PASS");return 0;
}
