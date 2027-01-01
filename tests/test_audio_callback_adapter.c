#define _GNU_SOURCE
#include "audio/audio_callback_adapter.h"
#include "native_audio_move_fixture.h"
#ifdef AUDIO_CALLBACK_PIC_FIXTURE
#include "build/audio_callback_hook.h"
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
typedef HANDLE TestThread;
typedef DWORD TestThreadId;
static TestThreadId thread_id(void) { return GetCurrentThreadId(); }
#else
#include <pthread.h>
#include <sys/mman.h>
typedef pthread_t TestThread;
typedef pthread_t TestThreadId;
static TestThreadId thread_id(void) { return pthread_self(); }
#endif
#define AT(p,t,o) (*(t *)((unsigned char *)(p)+(o)))
typedef AudioCallbackHolder *(SPAWN_ABI *NativeMove)(AudioCallbackHolder *,AudioCallbackHolder *);
static NativeMove native_move;
static void *native_fixture_memory;
#ifdef AUDIO_CALLBACK_PIC_FIXTURE
static void *callback_fixture_memory;
#endif
static struct {
    __typeof__(&audio_callback_initialize) initialize;
    __typeof__(&audio_callback_make) make;
    __typeof__(&audio_callback_copy) copy;
    __typeof__(&audio_callback_destroy) destroy;
    __typeof__(&audio_callback_attach) attach;
} callbacks = {
#ifndef AUDIO_CALLBACK_PIC_FIXTURE
    audio_callback_initialize,audio_callback_make,audio_callback_copy,audio_callback_destroy,audio_callback_attach
#else
    0
#endif
};
#define audio_callback_initialize callbacks.initialize
#define audio_callback_make callbacks.make
#define audio_callback_copy callbacks.copy
#define audio_callback_destroy callbacks.destroy
#define audio_callback_attach callbacks.attach
static TestThreadId engine_thread;
static unsigned allocations,frees,destroyed,functor_frees,attached;
static uint64_t object_table[16],vehicle_table[1],physics_table[0x1400/8],simulation_table[1],type_info_table[1];
static void *control_table[2];
static _Alignas(16) unsigned char car[0x9500],original[sizeof(car)],info[0x700],physics[16],simulation[0xe0];
static uint64_t car_list[1],vector[3];
static SpawnCommand command;
static void SPAWN_ABI destroy_data(void *control)
{ assert(AT(control,uint32_t,8)==0);__atomic_add_fetch(&destroyed,1,__ATOMIC_RELAXED); }
static void SPAWN_ABI delete_control(void *control)
{ assert(AT(control,uint32_t,8)==0 && AT(control,uint32_t,12)==0);__atomic_add_fetch(&frees,1,__ATOMIC_RELAXED);free(control); }
static void SPAWN_ABI free_functor(void *memory,uint64_t bytes)
{ assert(bytes==sizeof(AudioCallbackFunctor));__atomic_add_fetch(&functor_frees,1,__ATOMIC_RELAXED);free(memory); }
static AudioRequestRef make_reference(void)
{
    unsigned char *control=calloc(1,32);assert(control);++allocations;
    AT(control,void *,0)=control_table;AT(control,uint32_t,8)=AT(control,uint32_t,12)=1;
    AT(control,void *,16)=object_table;return (AudioRequestRef){control+16,control};
}
static void SPAWN_ABI attach(void **owner,const AudioNativeCompletion *result)
{
    assert(thread_id()==engine_thread && owner && *owner==car && result->resource && result->status==5);
    AudioRequestRef refs[3]={*result->resource,result->audio_interface,result->telemetry};
    const unsigned offsets[3]={0x8248,0x8238,0x8228};
    for(unsigned i=0;i<3;i++) {
        assert(refs[i].data && refs[i].control && AT(refs[i].control,uint32_t,8)>=1);
        __atomic_add_fetch(&AT(refs[i].control,uint32_t,8),1,__ATOMIC_RELAXED);
        AudioRequestRef previous={AT(car,void *,offsets[i]),AT(car,void *,offsets[i]+8)};
        AT(car,void *,offsets[i])=refs[i].data;AT(car,void *,offsets[i]+8)=refs[i].control;
        audio_request_release(&previous);
    }
    ++attached;
}
static void release_car_audio(void)
{
    const unsigned offsets[4]={0x8248,0x8238,0x8228,0x8218};
    for(unsigned i=0;i<4;i++) {
        AudioRequestRef reference={AT(car,void *,offsets[i]),AT(car,void *,offsets[i]+8)};
        AT(car,void *,offsets[i])=AT(car,void *,offsets[i]+8)=0;audio_request_release(&reference);
    }
}
static void world(void)
{
    memset(car,0,sizeof(car));memset(info,0,sizeof(info));memset(physics,0,sizeof(physics));memset(simulation,0,sizeof(simulation));
    AT(car,void *,0)=vehicle_table;AT(car,void *,0x2e0)=info;AT(car,void *,0x7740)=physics;
    AT(car,uint32_t,0x78e8)=AT(info,uint32_t,0x6b4)=7;
    AT(car,void *,0x9450)=simulation;AT(physics,void *,0)=physics_table;
    AT(info,uint32_t,0)=342;AT(info,uint32_t,0x308)=42;
    AT(simulation,void *,0)=simulation_table;AT(simulation,void *,0xd0)=vector;
    car_list[0]=(uint64_t)car;vector[0]=(uint64_t)car_list;vector[1]=vector[2]=vector[0]+8;
    command=(SpawnCommand){.car=car,.state=SP_READY,.thread_id=488,.new_generation=42,.requested_car_id=342,
        .simulation=(uint64_t)simulation,.simulation_vt=(uint64_t)simulation_table,
        .vehicle_vt=(uint64_t)vehicle_table,.physics_vt=(uint64_t)physics_table};
    memcpy(original,car,sizeof(car));
}
static void init(AudioCallbackRuntime *runtime)
{ assert(audio_callback_initialize(runtime,42,type_info_table,free_functor)); }
static void start_refs(AudioRequestRef refs[3],AudioNativeCompletion *result)
{
    for(unsigned i=0;i<3;i++)refs[i]=make_reference();
    *result=(AudioNativeCompletion){.status=5,.resource=&refs[0],.audio_interface=refs[1],.telemetry=refs[2]};
}
static void drop_refs(AudioRequestRef refs[3])
{ for(unsigned i=0;i<3;i++)audio_request_release(&refs[i]); }
typedef struct {
    AudioCallbackHolder holder;
    AudioNativeCompletion result;
    AudioRequestRef resource;
    unsigned wait,go,hold_tail,allow_destroy;
} Producer;
static void produce(Producer *producer)
{
    assert(thread_id()!=engine_thread);
    while(producer->wait && !__atomic_load_n(&producer->go,__ATOMIC_ACQUIRE)) { }
    AudioCallbackHolder moved={0};assert(native_move(&moved,&producer->holder)==&moved);
    assert(!producer->holder.active);
    moved.active->table->invoke(moved.active,&producer->result);
    while(producer->hold_tail && !__atomic_load_n(&producer->allow_destroy,__ATOMIC_ACQUIRE)) { }
    audio_callback_destroy(&moved);
}
#ifdef _WIN32
static DWORD WINAPI worker(void *context) { produce(context);return 0; }
static TestThread launch(Producer *producer)
{ HANDLE t=CreateThread(NULL,0,worker,producer,0,NULL);assert(t);return t; }
static void join(TestThread t) { assert(WaitForSingleObject(t,10000)==WAIT_OBJECT_0);CloseHandle(t); }
#else
static void *worker(void *context) { produce(context);return NULL; }
static TestThread launch(Producer *producer)
{ TestThread t;assert(!pthread_create(&t,NULL,worker,producer));return t; }
static void join(TestThread t) { assert(!pthread_join(t,NULL)); }
#endif
static void *map_fixture(const unsigned char *code,size_t bytes,void **allocation)
{
    size_t mapped=(bytes+16+4095)&~(size_t)4095;
#ifdef _WIN32
    void *memory=VirtualAlloc(NULL,mapped,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(memory);
    memset(memory,0,16);memcpy((unsigned char *)memory+16,code,bytes);DWORD old;
    assert(VirtualProtect(memory,mapped,PAGE_EXECUTE_READ,&old));assert(FlushInstructionCache(GetCurrentProcess(),memory,mapped));
#else
    void *memory=mmap(NULL,mapped,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(memory!=MAP_FAILED);
    /* UBSan checks metadata immediately before indirect-call entry points.
     * Keep a readable zero prefix for this uninstrumented native-code fixture. */
    memset(memory,0,16);memcpy((unsigned char *)memory+16,code,bytes);assert(!mprotect(memory,mapped,PROT_READ|PROT_EXEC));
#endif
    *allocation=memory;return (unsigned char *)memory+16;
}
static void install_native_fixture(void)
{
    native_move=(NativeMove)map_fixture(native_audio_move_fixture,sizeof(native_audio_move_fixture),&native_fixture_memory);
#ifdef AUDIO_CALLBACK_PIC_FIXTURE
    unsigned char *base=map_fixture(audio_callback_hook_bytes,sizeof(audio_callback_hook_bytes),&callback_fixture_memory);
    callbacks.initialize=(__typeof__(callbacks.initialize))(base+AUDIO_CALLBACK_INITIALIZE);
    callbacks.make=(__typeof__(callbacks.make))(base+AUDIO_CALLBACK_MAKE);
    callbacks.copy=(__typeof__(callbacks.copy))(base+AUDIO_CALLBACK_COPY);
    callbacks.destroy=(__typeof__(callbacks.destroy))(base+AUDIO_CALLBACK_DESTROY);
    callbacks.attach=(__typeof__(callbacks.attach))(base+AUDIO_CALLBACK_ATTACH);
#endif
}
int main(void)
{
    engine_thread=thread_id();control_table[0]=(void *)destroy_data;control_table[1]=(void *)delete_control;
    install_native_fixture();world();
    AudioAttachApi api={.audio_interface_vtable=(uint64_t)object_table,.attach=attach};
    AudioCallbackRuntime runtime={0};init(&runtime);
#ifdef AUDIO_CALLBACK_PIC_FIXTURE
    assert((uintptr_t)runtime.table.copy>(uintptr_t)callback_fixture_memory &&
           (uintptr_t)runtime.table.copy<(uintptr_t)callback_fixture_memory+sizeof(audio_callback_hook_bytes)+16);
#endif
    AudioCallbackHolder a={0},b={0},c={0};assert(audio_callback_make(&runtime,&a));
    assert(!audio_callback_initialize(&runtime,43,type_info_table,free_functor));
    assert(a.active->table->type(a.active)==&runtime.type_info);
    assert(runtime.type_info.vtable==type_info_table && !strcmp(runtime.type_info.name,".?AVFH6MPAudioCompletionBridge@@"));
    assert(a.active->table->target(a.active)==&a.active->runtime);
    assert(audio_callback_copy(&b,&a) && runtime.bridge.callback_leases==2);
    assert(native_move(&c,&b)==&c && !b.active && runtime.bridge.callback_leases==2);
    audio_callback_destroy(&b);assert(runtime.bridge.callback_leases==2);
    AudioCallbackFunctor *heap=malloc(sizeof(*heap));assert(heap);
    assert(a.active->table->copy(a.active,heap)==heap);AudioCallbackHolder heap_source={.active=heap},heap_target={0};
    assert(native_move(&heap_target,&heap_source)==&heap_target && !heap_source.active && heap_target.active==heap);
    assert(runtime.bridge.callback_leases==3);audio_callback_destroy(&heap_target);assert(functor_frees==1);
    audio_callback_destroy(&a);audio_bridge_cancel(&runtime.bridge);assert(!audio_bridge_quiescent(&runtime.bridge));
    audio_callback_destroy(&c);assert(audio_bridge_quiescent(&runtime.bridge));
    AudioCallbackHolder empty={0};assert(native_move(&a,&empty)==&a && !a.active);
    puts("AUDIO_CALLBACK_NATIVE_MOVE_COPY_INLINE_HEAP_RTTI_AND_DESTRUCTION=PASS");

    init(&runtime);AudioRequestRef refs[3];AudioNativeCompletion result;start_refs(refs,&result);
    Producer producer={.result=result};producer.resource=refs[0];producer.result.resource=&producer.resource;
    assert(audio_callback_make(&runtime,&a) && audio_callback_copy(&producer.holder,&a));
    audio_callback_destroy(&a);TestThread t=launch(&producer);join(t);
    assert(!attached && runtime.bridge.callback_leases==0 && !memcmp(car,original,sizeof(car)));
    drop_refs(refs); /* Only the bridge now owns these three objects. */
    memset(&producer.result,0,sizeof(producer.result));memset(&producer.resource,0,sizeof(producer.resource));
    assert(audio_callback_attach(&runtime,&command,488,&api)==AUDIO_ATTACH_DONE && attached==1);
    assert(audio_callback_attach(&runtime,&command,488,&api)==AUDIO_ATTACH_WAITING && attached==1);
    assert(AT(car,uint32_t,0x78e8)==7 && AT(car,unsigned char,0x9278)==0);
    release_car_audio();audio_bridge_cancel(&runtime.bridge);assert(audio_bridge_quiescent(&runtime.bridge));
    assert(allocations==frees && destroyed==frees);
    puts("AUDIO_CALLBACK_WORKER_PUBLISH_ENGINE_ATTACH_ONCE_OWNERSHIP=PASS");

    for(unsigned failure=0;failure<8;failure++) {
        world();init(&runtime);start_refs(refs,&result);assert(audio_callback_make(&runtime,&a));
        a.active->table->invoke(a.active,&result);
        SpawnCommand invalid=command;uint64_t tid=488;
        if(failure==0)tid=489;
        if(failure==1)invalid.new_generation=43;
        if(failure==2)invalid.state=SP_REMOVE;
        if(failure==3)invalid.car=(void *)1; /* Must refuse BEFORE dereferencing. */
        if(failure==4)invalid.requested_car_id=999;
        if(failure==5)AT(physics,uint64_t,0)=1;
        if(failure==6)AT(info,uint32_t,0x308)=43;
        if(failure==7)AT(car,uint64_t,0x8238)=1; /* Existing sound must not be replaced. */
        unsigned count=attached;
        assert(audio_callback_attach(&runtime,&invalid,tid,&api)==AUDIO_ATTACH_REFUSED && attached==count);
        for(unsigned i=0;i<3;i++)assert(AT(refs[i].control,uint32_t,8)==1);
        assert(!audio_bridge_quiescent(&runtime.bridge));audio_callback_destroy(&a);assert(audio_bridge_quiescent(&runtime.bridge));
        drop_refs(refs);
    }
    assert(allocations==frees && destroyed==frees);
    puts("AUDIO_CALLBACK_STALE_THREAD_REMOVAL_MEMBERSHIP_MODEL_PHYSICS_AND_EXISTING_AUDIO_REFUSAL=PASS");

    for(unsigned i=0;i<128;i++) {
        world();init(&runtime);start_refs(refs,&result);
        producer=(Producer){.result=result,.resource=refs[0],.wait=1,.hold_tail=1};producer.result.resource=&producer.resource;
        assert(audio_callback_make(&runtime,&a) && audio_callback_copy(&producer.holder,&a));
        audio_callback_destroy(&a);t=launch(&producer);
        assert(!audio_bridge_quiescent(&runtime.bridge));
        if(i&1)__atomic_store_n(&producer.go,1,__ATOMIC_RELEASE);
        audio_bridge_cancel(&runtime.bridge);assert(!audio_bridge_quiescent(&runtime.bridge));
        __atomic_store_n(&producer.go,1,__ATOMIC_RELEASE);
        __atomic_store_n(&producer.allow_destroy,1,__ATOMIC_RELEASE);join(t);audio_bridge_cancel(&runtime.bridge);
        assert(audio_bridge_quiescent(&runtime.bridge));assert(!memcmp(car,original,sizeof(car)));
        drop_refs(refs);assert(allocations==frees && destroyed==frees);
    }
    puts("AUDIO_CALLBACK_128_NATIVE_MOVE_WORKER_CANCEL_LIFETIMES=PASS");
#ifdef AUDIO_CALLBACK_PIC_FIXTURE
    /* Every callback lease is gone and every worker has joined. This private
     * fixture owns the mapping; no native game process was opened or modified. */
    assert(audio_bridge_quiescent(&runtime.bridge));
#ifdef _WIN32
    assert(VirtualFree(callback_fixture_memory,0,MEM_RELEASE));
#else
    assert(!munmap(callback_fixture_memory,(sizeof(audio_callback_hook_bytes)+16+4095)&~(size_t)4095));
#endif
    puts("AUDIO_CALLBACK_RELOCATED_MODULE_NATIVE_ABI_AND_CODE_RELEASE=PASS");
#endif
#ifdef _WIN32
    assert(VirtualFree(native_fixture_memory,0,MEM_RELEASE));
#else
    assert(!munmap(native_fixture_memory,4096));
#endif
    return 0;
}
#ifdef _WIN32
void entry(void) { ExitProcess((UINT)main()); }
#endif
