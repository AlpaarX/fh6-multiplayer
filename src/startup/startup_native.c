/* Launcher-only native-duration loading spinner omits legal/logo/video actors.
 * No executable patches, asset changes, synthetic input, or save operations. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdint.h>
#include "native/process_support.h"
#include "startup_shared.h"
#include "startup_flow_dispatch_native.h"
#include "startup_house_queue_native.h"

static uintptr_t image;
static HANDLE mapping,mutex;
static StartupShared *shared;
static uint64_t began;
static DWORD producer;
typedef void (*StartupBuilder)(void *,uint32_t,uint32_t,uint32_t,uint32_t);
static StartupBuilder original;
static StartupDiagnostics diagnostic;
static volatile LONG running,retired,hooked,called,completed,entries,changed,restored,error,status;
static volatile LONG flow_finished,flow_dispatch_installed,flow_dispatch_retired;
static int flow_enabled;
static StartupHouseQueueState house_state;
static struct {uint32_t calls,valid,thread,owner,active;uint64_t domain,current;} context_diagnostic;
/* Status1 waiting,2 hooked,3 validated observation,4 observation refused,5 timeout,
 * 6 producer ended,7 error. Keep the DLL pinned for copied callback safety. */
static int writable(uintptr_t at,size_t bytes)
{
    if(at<0x10000 || at>=UINT64_C(0x800000000000) || bytes>UINT64_C(0x800000000000)-at)return 0;
    uintptr_t end=at+bytes;
    while(at<end) {
        MEMORY_BASIC_INFORMATION info;
        if(!VirtualQuery((void *)at,&info,sizeof(info)) || info.State!=MEM_COMMIT ||
           (info.Protect!=PAGE_READWRITE && info.Protect!=PAGE_WRITECOPY))return 0;
        uintptr_t next=(uintptr_t)info.BaseAddress+info.RegionSize;
        if(next<=at)return 0;at=next<end?next:end;
    }
    return 1;
}
static int current(void)
{
    if(retired || !shared || !mutex)return 0;
    if(WaitForSingleObject(mutex,0)!=WAIT_OBJECT_0)return -1;
    uint64_t now=GetTickCount64();
    int valid=shared->magic==STARTUP_MAGIC && shared->bytes==sizeof(*shared) && shared->enabled==1 &&
        shared->producer && (!producer || producer==shared->producer) && shared->heartbeat &&
        now>=shared->heartbeat && now-shared->heartbeat<=2000 && now>=began && now-began<(flow_enabled?105000u:60000u);
    if(valid && !producer)producer=shared->producer;
    ReleaseMutex(mutex);return valid;
}
static void publish(void)
{
    if(shared && mutex && WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) {
        shared->status=(uint32_t)status;shared->error=(uint32_t)error;
        shared->hooked=(uint32_t)hooked;shared->called=(uint32_t)called;shared->entries=(uint32_t)entries;
        shared->changed=(uint32_t)changed;shared->restored=(uint32_t)restored;
        if(completed)memcpy(&shared->diagnostic,&diagnostic,sizeof(diagnostic));
        shared->house.attempted=house_state.attempted;shared->house.applied=house_state.applied;
        shared->house.error=house_state.error;shared->house.step=house_state.step;
        shared->house.service=house_state.service;shared->house.module=house_state.module;shared->house.control=house_state.control;
        shared->house.thread=house_state.thread;shared->house.gate_before=house_state.gate_before;shared->house.gate_after=house_state.gate_after;
        shared->house.released=house_state.released;shared->house.selector_ready=house_state.selector_ready;
        shared->house.prepared=house_state.prepared;shared->house.already_false=house_state.already_false;
        shared->context_calls=context_diagnostic.calls;shared->context_valid=context_diagnostic.valid;
        shared->context_thread=context_diagnostic.thread;shared->context_owner=context_diagnostic.owner;
        shared->context_active=context_diagnostic.active;shared->context_domain=context_diagnostic.domain;
        shared->context_current=context_diagnostic.current;
        shared->flow_dispatch_installed=(uint32_t)flow_dispatch_installed;shared->flow_dispatch_retired=(uint32_t)flow_dispatch_retired;
        shared->flow_dispatch_error=startup_flow_dispatch_error();shared->flow_dispatch_active=startup_flow_dispatch_active();
        shared->flow_dispatch_pending=(uint32_t)startup_flow_dispatch_pending();
        ReleaseMutex(mutex);
    }
}
static int flow_live(void) {return current()==1;}
static int flow_context(void)
{
    /* Exact established garage AVUI domain contract, on the actual UI callback.
     * Getters only read current native context; never synthesize a TLS scope. */
    static const unsigned char heads[3][16]={
        {0x48,0x83,0xec,0x28,0x48,0x8b,0x0d,0x55,0x8c,0xce,0x06,0xe8,0x00,0xe3,0xd2,0xfc},
        {0x8b,0x15,0xea,0x5c,0xf7,0x06,0x65,0x48,0x8b,0x04,0x25,0x58,0,0,0,0x48},
        {0x48,0x83,0xec,0x28,0x48,0x8b,0x0d,0x65,0x07,0xcf,0x06,0xe8,0x10,0x5e,0xd3,0xfc}};
    const uintptr_t rvas[3]={0x3D3CFE0,0x3C60150,0x3D354D0};unsigned char observed[16];
    ++context_diagnostic.calls;context_diagnostic.valid=0;
    context_diagnostic.thread=GetCurrentThreadId();context_diagnostic.active=0;
    context_diagnostic.domain=0;context_diagnostic.current=0;
    if(!read_exact(GetCurrentProcess(),image+0xA96EEAC,&context_diagnostic.owner,4) ||
       context_diagnostic.owner!=context_diagnostic.thread)return 0;
    for(unsigned i=0;i<3;i++)
        if(!read_exact(GetCurrentProcess(),image+rvas[i],observed,sizeof(observed)) ||
           memcmp(observed,heads[i],sizeof(observed)))return 0;
    context_diagnostic.active=((unsigned char (*)(void))(image+rvas[0]))()!=0;
    if(!context_diagnostic.active)return 0;
    uintptr_t domain=(uintptr_t)((void *(*)(unsigned))(image+rvas[1]))(1);
    uintptr_t current_context=(uintptr_t)((void *(*)(void))(image+rvas[2]))();
    context_diagnostic.domain=domain;context_diagnostic.current=current_context;
    context_diagnostic.valid=domain && domain==current_context;
    return context_diagnostic.valid;
}
static void flow_publish(const StartupFlowState *f)
{
    if(shared && mutex && WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) {
        StartupFlowDiagnostics *d=&shared->flow;
        d->page=f->page;d->owner_thread=f->owner_thread;d->stage=f->stage;d->error=f->error;
        d->phase=f->phase;d->ready=f->ready;d->start_calls=f->start_calls;d->continue_calls=f->continue_calls;
        d->active=f->active;d->initial_setup=f->initial_setup;d->blocked=f->blocked;d->benchmark_pending=f->benchmark_pending;
        d->selected_index=f->selected_index;d->head_read_mask=f->head_read_mask;d->head_match_mask=f->head_match_mask;
        memcpy(d->helper_heads,f->helper_heads,sizeof(d->helper_heads));
        ReleaseMutex(mutex);
    }
    if(f->stage==STARTUP_FLOW_LOADING)InterlockedExchange(&flow_finished,1);
}
static int house_fresh(void) {return flow_live() && flow_context();}
static int flow_prepare_house(void *page)
{
    int prepared=startup_house_queue_apply(image,page,house_fresh,&house_state);
    publish();return prepared;
}
static void startup_builder(void *,uint32_t,uint32_t,uint32_t,uint32_t);
static void restore(void)
{
    if(!original)return;
    if(!writable(image+0xA810EA8,8)) {error=8;status=7;return;}
    void *previous=InterlockedCompareExchangePointer((void *volatile *)(image+0xA810EA8),(void *)original,(void *)startup_builder);
    if(previous==(void *)startup_builder || previous==(void *)original)InterlockedExchange(&restored,1);
    else if(hooked) {InterlockedExchange(&error,7);InterlockedExchange(&status,7);}
}
static int refusal(unsigned reason,unsigned entry)
{diagnostic.refusal=reason;diagnostic.failed_entry=entry;return 0;}
static int inspect_config(void *config)
{
    unsigned char snapshot[0x890];
    memset(&diagnostic,0,sizeof(diagnostic));diagnostic.config=(uintptr_t)config;
    diagnostic.failed_entry=UINT32_MAX;
    diagnostic.writable=writable((uintptr_t)config,sizeof(snapshot));
    if(!diagnostic.writable)return refusal(1,UINT32_MAX);
    diagnostic.readable=read_exact(GetCurrentProcess(),(uintptr_t)config,snapshot,sizeof(snapshot));
    if(!diagnostic.readable)return refusal(2,UINT32_MAX);
    uint32_t count=field32(snapshot,0x880);diagnostic.count=count;diagnostic.flags=field32(snapshot,0x884);
    if(count<=8) {
        for(unsigned i=0;i<count && i<5;i++) {
            size_t at=0x90+(size_t)i*0x110;
            diagnostic.types[i]=field32(snapshot,at+0x10);
            memcpy(diagnostic.starts+i,snapshot+at+0x18,8);
            memcpy(diagnostic.durations+i,snapshot+at+0x20,8);
        }
        if(count) {
            size_t path=0x90+(size_t)(count-1)*0x110+0x40;
            diagnostic.path_length=field64(snapshot,path+16);diagnostic.path_capacity=field64(snapshot,path+24);
            uintptr_t text=diagnostic.path_capacity>15 ? (uintptr_t)field64(snapshot,path):(uintptr_t)config+path;
            if(diagnostic.path_length<=diagnostic.path_capacity && diagnostic.path_capacity<=1048576) {
                SIZE_T n=diagnostic.path_length<sizeof(diagnostic.path)-1 ?
                    (SIZE_T)diagnostic.path_length:sizeof(diagnostic.path)-1;
                if(!read_exact(GetCurrentProcess(),text,diagnostic.path,n))diagnostic.path[0]=0;
            }
        }
    }
    if(count!=3)return refusal(3,UINT32_MAX);
    if(diagnostic.flags!=0x00010100)return refusal(10,UINT32_MAX);
    const uint64_t native_video_bits=UINT64_C(0x40364cccc0000000);
    double native_video_duration;memcpy(&native_video_duration,&native_video_bits,8);
    const char expected[]="game:\\media\\UI\\videos\\T10_MS_Combined.bk2";
    for(unsigned i=0;i<count;i++) {
        size_t at=0x90+(size_t)i*0x110;double start,duration;
        memcpy(&start,snapshot+at+0x18,8);memcpy(&duration,snapshot+at+0x20,8);
        if(field32(snapshot,at+0x10)!=(i==2?2u:1u))return refusal(4,i);
        if(!isfinite(start) || !isfinite(duration) || start<0 || start>120 || duration<=0 || duration>60)return refusal(5,i);
        if(start!=(i==2?6.0:0.0))return refusal(6,i);
        if(duration!=(i==2?native_video_duration:6.0))return refusal(7,i);
    }
    size_t path=0x90+2*0x110+0x40;
    uint64_t length=field64(snapshot,path+16),capacity=field64(snapshot,path+24);
    uintptr_t text=(uintptr_t)config+path;
    if(length!=sizeof(expected)-1 || length>capacity || capacity>1048576)return refusal(8,2);
    if(capacity>15)text=(uintptr_t)field64(snapshot,path);
    char actual[sizeof(expected)];
    if(!read_exact(GetCurrentProcess(),text,actual,sizeof(actual)) || memcmp(actual,expected,sizeof(actual)))return refusal(9,2);
    const char spinner_expected[]="game:\\media\\UI\\Textures\\Data_Bound\\UI_Symbols\\LoadingSpinner_Lg.png";
    size_t spinner_path=0x110+0xD0;
    uint64_t spinner_length=field64(snapshot,spinner_path+16),spinner_capacity=field64(snapshot,spinner_path+24);
    uintptr_t spinner_text=(uintptr_t)config+spinner_path;
    if(spinner_length!=sizeof(spinner_expected)-1 || spinner_length>spinner_capacity || spinner_capacity>1048576)
        return refusal(11,1);
    if(spinner_capacity>15)spinner_text=(uintptr_t)field64(snapshot,spinner_path);
    char spinner_actual[sizeof(spinner_expected)];
    if(!read_exact(GetCurrentProcess(),spinner_text,spinner_actual,sizeof(spinner_actual)) ||
       memcmp(spinner_actual,spinner_expected,sizeof(spinner_actual)))return refusal(12,1);
    /* Native record ctor/dtor/copy prove POD + two MSVC strings + external
     * reference, with no self-pointers. Swap COMPLETE records, including both
     * owned strings and the reference, retaining each ownership exactly once.
     * The spinner keeps its original geometry and six-second lifetime. */
    memcpy(config,snapshot+0x110,0x110);
    memcpy((unsigned char *)config+0x110,snapshot,0x110);
    uint32_t active_count=1;memcpy((unsigned char *)config+0x880,&active_count,4);
    diagnostic.reserved=7;
    InterlockedExchange(&changed,1);
    InterlockedExchange(&entries,1);
    return 1;
}
static __declspec(noinline) void startup_builder(void *config,uint32_t a,uint32_t b,uint32_t c,uint32_t d)
{
    StartupBuilder native=original;if(!native)return;
    native(config,a,b,c,d);
    if(InterlockedCompareExchange(&called,1,0)==0) {
        if(current()==1) {
            StartupDiagnostics owner={0};
            /* Unwind only this wrapper's own frame. The native caller keeps its
             * viewport in nonvolatile RDI across call RBX at RVA10FC2E0. */
            CONTEXT context;memset(&context,0,sizeof(context));
            RtlCaptureContext(&context);
            DWORD64 module=0,frame=0;void *handler=NULL;
            PRUNTIME_FUNCTION function=RtlLookupFunctionEntry(context.Rip,&module,NULL);
            owner.callback_thread=GetCurrentThreadId();
            MEMORY_BASIC_INFORMATION info;
            if(function && VirtualQuery((void *)(uintptr_t)startup_builder,&info,sizeof(info)) &&
               module==(DWORD64)(uintptr_t)info.AllocationBase &&
               context.Rip>=module+function->BeginAddress && context.Rip<module+function->EndAddress) {
                RtlVirtualUnwind(UNW_FLAG_NHANDLER,module,context.Rip,function,&context,&handler,&frame,NULL);
                owner.caller=context.Rip;owner.viewport=context.Rdi;
                if(context.Rip==image+0x10FC2E2 &&
                   read_exact(GetCurrentProcess(),context.Rdi,&owner.viewport_vt,8) &&
                   owner.viewport_vt==image+0x65AE9D0 &&
                   read_exact(GetCurrentProcess(),context.Rdi+0x200,&owner.renderer,8) &&
                   read_exact(GetCurrentProcess(),owner.renderer,&owner.renderer_vt,8) &&
                   owner.renderer_vt==image+0x65AF3E8)owner.owner_valid=1;
            }
            int valid=0;
            if(owner.owner_valid)valid=inspect_config(config);
            else {
                memset(&diagnostic,0,sizeof(diagnostic));diagnostic.config=(uintptr_t)config;
                diagnostic.failed_entry=UINT32_MAX;diagnostic.refusal=13;
            }
            diagnostic.callback_thread=owner.callback_thread;diagnostic.caller=owner.caller;
            diagnostic.viewport=owner.viewport;diagnostic.viewport_vt=owner.viewport_vt;
            diagnostic.renderer=owner.renderer;diagnostic.renderer_vt=owner.renderer_vt;
            diagnostic.owner_valid=owner.owner_valid;
            InterlockedExchange(&status,valid && diagnostic.owner_valid?3:4);
            if(!valid || !diagnostic.owner_valid)InterlockedExchange(&error,4);
        } else {InterlockedExchange(&error,5);InterlockedExchange(&status,4);}
        restore();InterlockedExchange(&completed,1);publish();
    }
}

static int identity(void)
{
    image=(uintptr_t)GetModuleHandleW(L"forzahorizon6.exe");WCHAR path[2048];BYTE digest[32];
    return image && known_header(GetCurrentProcess(),image) && GetModuleFileNameW((HMODULE)image,path,2048) &&
        hash_file(path,digest) && !memcmp(digest,expected_digest,32);
}
static int native_guard(void)
{
    static const unsigned char builder[16]={0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x48,0x89,0x68,0x18,0x48,0x89,0x70,0x20,0x57};
    static const unsigned char setter[8]={0x48,0x89,0x0d,0x31,0xf7,0xdc,0x09,0xc3};
    static const unsigned char consumer[25]={0x48,0x8b,0x15,0x3b,0xe0,0xdd,0x09,0x48,0x85,0xd2,0x74,0x0d,
        0x48,0x8b,0x4f,0x30,0x48,0x8b,0x01,0xff,0x90,0xa8,0x05,0x00,0x00};
    unsigned char bytes[25];
    return read_exact(GetCurrentProcess(),image+0xEBD510,bytes,sizeof(builder)) && !memcmp(bytes,builder,sizeof(builder)) &&
        read_exact(GetCurrentProcess(),image+0xA41770,bytes,sizeof(setter)) && !memcmp(bytes,setter,sizeof(setter)) &&
        read_exact(GetCurrentProcess(),image+0xA32E66,bytes,sizeof(consumer)) && !memcmp(bytes,consumer,sizeof(consumer)) &&
        writable(image+0xA810EA8,8);
}
static DWORD WINAPI worker(void *unused)
{
    (void)unused;WCHAR name[96],lock[96];began=GetTickCount64();startup_names(GetCurrentProcessId(),name,lock);
    mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,lock);
    mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    shared=mapping?MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
    if(!mutex || !shared)return 1;
    status=1;
    int authorized;
    do {authorized=current();if(authorized<0)Sleep(5);}while(authorized<0 && GetTickCount64()-began<2000);
    HMODULE pinned=NULL;
    if(authorized!=1 || !identity() || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        (const WCHAR *)(uintptr_t)worker,&pinned)) {error=1;status=7;publish();return 1;}
    if(WaitForSingleObject(mutex,1000)==WAIT_OBJECT_0) {
        flow_enabled=shared->flow_enabled==1;ReleaseMutex(mutex);
    }
    for(;;) {
        if(completed && (!flow_enabled || flow_finished))break;
        uint64_t now=GetTickCount64();
        if(now-began>=(flow_enabled?105000u:60000u)) {error=6;status=5;break;}
        int fresh=current();
        if(fresh<0) {Sleep(5);continue;}
        if(!fresh) {status=6;break;}
        if(!hooked && native_guard()) {
            uintptr_t slot=0;
            if(!read_exact(GetCurrentProcess(),image+0xA810EA8,&slot,8)) {error=2;status=7;break;}
            if(slot==image+0xEBD510) {
                original=(StartupBuilder)slot;MemoryBarrier();
                void *previous=InterlockedCompareExchangePointer((void *volatile *)(image+0xA810EA8),(void *)startup_builder,(void *)slot);
                if(previous==(void *)slot) {InterlockedExchange(&hooked,1);InterlockedCompareExchange(&status,2,1);}
            }
        }
        if(flow_enabled && !flow_dispatch_installed) {
            StartupFlowDispatchCallbacks callbacks={flow_live,flow_context,flow_publish,flow_prepare_house};
            if(startup_flow_dispatch_install(image,&callbacks))InterlockedExchange(&flow_dispatch_installed,1);
        }
        if(flow_enabled && flow_dispatch_installed && !flow_finished)startup_flow_dispatch_queue();
        publish();Sleep(5);
    }
    InterlockedExchange(&retired,1);restore();
    if(flow_enabled) {
        uint64_t deadline=GetTickCount64()+2000;
        do {
            if(startup_flow_dispatch_retire()) {InterlockedExchange(&flow_dispatch_retired,1);break;}
            Sleep(5);
        }while(GetTickCount64()<deadline);
    }
    publish();
    /* Viewport may retain its own copied wrapper. It always forwards native;
     * the one-shot called flag and retired guard forbid any later mutation. */
    return 0;
}
__declspec(dllexport) DWORD WINAPI StartupEnable(void *unused)
{
    (void)unused;if(InterlockedCompareExchange(&running,1,0))return ERROR_BUSY;
    HANDLE thread=CreateThread(NULL,0,worker,NULL,0,NULL);
    if(!thread) {InterlockedExchange(&running,0);return GetLastError();}
    CloseHandle(thread);return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved)
{
    (void)reserved;if(reason==DLL_PROCESS_ATTACH) {DisableThreadLibraryCalls(module);StartupEnable(NULL);}return TRUE;
}
