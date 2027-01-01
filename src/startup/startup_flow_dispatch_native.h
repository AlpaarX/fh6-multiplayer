#pragma once
/* Fresh-launch startup work on the engine's existing UI dispatcher. No native
 * vtable, code, input event, or TLS state is interposed or synthesized. The
 * producer validates the image and owns the launch lease. Callables carry no
 * borrowed game objects; a page is located/retained/released only at execution
 * on its native UI owner thread. All callback code stays pinned after retire. */
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include "accounts/account_bar_locator.h"
#include "startup_flow_native.h"

/* Boundary injection for isolated actual-header lifecycle fixtures. Defaults
 * preserve production reads, supported-build native calls and flow execution. */
#ifndef STARTUP_FLOW_DISPATCH_READ
#define STARTUP_FLOW_DISPATCH_READ(at,out,bytes) startup_flow_read((at),(out),(bytes))
#endif
#ifndef STARTUP_FLOW_DISPATCH_ADDRESS
#define STARTUP_FLOW_DISPATCH_ADDRESS(rva) (sfd.image+(rva))
#endif
#ifndef STARTUP_FLOW_DISPATCH_TICK
#define STARTUP_FLOW_DISPATCH_TICK(...) startup_flow_tick(__VA_ARGS__)
#endif
static int sfd_read(uintptr_t at,void *out,SIZE_T bytes)
{return STARTUP_FLOW_DISPATCH_READ(at,out,bytes);}
static int sfd_q(uintptr_t at,uintptr_t *out) {return sfd_read(at,out,8);}
static int sfd_u(uintptr_t at,uint32_t *out) {return sfd_read(at,out,4);}

typedef struct {
    int (*live)(void);
    int (*context)(void);
    void (*publish)(const StartupFlowState *);
    int (*before_continue)(void *); /* Optional preparation on retained UI page. */
} StartupFlowDispatchCallbacks;

typedef struct StartupDispatchWork {const void *vtable;} StartupDispatchWork;
static struct {
    uintptr_t image;
    DWORD producer_thread; /* queue/retire have one serialized worker producer. */
    StartupFlowDispatchCallbacks callbacks;
    StartupFlowState flow;
    volatile LONG installed,retired,pending,active,entered,allocations,error;
} sfd;
/* Errors:1 install,2 native dispatcher not ready/contract mismatch,3 allocation,
 * 4 wrong UI owner/context,5 page reference contract,6 incomplete registry,
 * 7 non-producer queue/retire caller. */
static int startup_flow_dispatch_pending(void)
{return (int)InterlockedCompareExchange(&sfd.pending,0,0);}
static uint32_t startup_flow_dispatch_active(void)
{return (uint32_t)InterlockedCompareExchange(&sfd.active,0,0);}
static uint32_t startup_flow_dispatch_error(void)
{return (uint32_t)InterlockedCompareExchange(&sfd.error,0,0);}
static int sfd_read_word(void *unused,uintptr_t at,uint64_t *out)
{(void)unused;return sfd_read(at,out,8);}
static int sfd_ref_writable(uintptr_t at)
{
    MEMORY_BASIC_INFORMATION info;
    return at>=0x10000 && !(at&3) && VirtualQuery((void *)at,&info,sizeof(info)) &&
        info.State==MEM_COMMIT && (info.Protect==PAGE_READWRITE || info.Protect==PAGE_WRITECOPY) &&
        at>=(uintptr_t)info.BaseAddress && at-(uintptr_t)info.BaseAddress<=info.RegionSize &&
        info.RegionSize-(at-(uintptr_t)info.BaseAddress)>=4;
}
static int sfd_receiver(uintptr_t page)
{
    uintptr_t type=0;uint32_t refs=0;
    return sfd_q(page,&type) && type==sfd.image+0x713E160 &&
        sfd_ref_writable(page+8) && sfd_u(page+8,&refs) && refs && refs<INT32_MAX;
}
static void sfd_release(uintptr_t page)
{
    /* Same established AVUI strong-reference ABI as the native key delegate. */
    if(!--*(volatile uint32_t *)(page+8))
        ((void (*)(void *))(STARTUP_FLOW_DISPATCH_ADDRESS(0x441840)))((void *)page);
}
static int sfd_ready(void)
{
    /* 38D2730 ->301CBF0(false) ->q(AA25C40)->A6B2F0(+28)->3AD4980.
     * The latter locks the native context and enqueues its owned callable.
     * Fixed proxy/context identities and domain/queue initialization were
     * captured at the ordinary title before any startup action. */
    static const struct {uintptr_t rva;unsigned char bytes[16];} checks[]={
        {0x38D2730,{0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x10,0x49,0x89,0x4b,0x08,0x57,0x48,0x83,0xec,0x60}},
        {0x301CBF0,{0x48,0x89,0x4c,0x24,0x08,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x70,0x48}},
        {0xA6B2F0,{0x48,0x8b,0x41,0x28,0xc3,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
        {0x3AD4980,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
        {0x441840,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xf2,0x38,0x82,0x03,0x48,0x85}}
    };
    unsigned char bytes[16];uintptr_t proxy=0,context=0,type=0,domain=0,data=0;
    uint32_t owner=0,counts[2]={0};
    for(unsigned i=0;i<sizeof(checks)/sizeof(*checks);i++)
        if(!sfd_read(sfd.image+checks[i].rva,bytes,sizeof(bytes)) ||
           memcmp(bytes,checks[i].bytes,sizeof(bytes)))return 0;
    return sfd_u(sfd.image+0xA96EEAC,&owner) && owner &&
        sfd_q(sfd.image+0xAA25C40,&proxy) &&
        sfd_q(proxy,&type) && type==sfd.image+0x6C39EE0 &&
        sfd_q(proxy+0x28,&context) &&
        sfd_q(context,&type) && type==sfd.image+0x6D5E5A0 &&
        sfd_q(context+0xB0,&domain) && domain &&
        sfd_q(context+0x40,&data) &&
        sfd_read(context+0x48,counts,sizeof(counts)) &&
        counts[1]<=counts[0] && counts[0]<=1048576 &&
        ((!counts[0] && !data) || (data>=0x10000 && data<UINT64_C(0x800000000000) && !(data&7)));
}
static StartupDispatchWork *sfd_clone(StartupDispatchWork *,void *);
static void sfd_empty(StartupDispatchWork *work) {(void)work;}
static void sfd_invoke(StartupDispatchWork *work)
{
    (void)work;InterlockedIncrement(&sfd.active);
    if(InterlockedCompareExchange(&sfd.entered,1,0)) {
        InterlockedDecrement(&sfd.active);return;
    }
    if(!sfd.retired && sfd.callbacks.live && sfd.callbacks.live()==1) {
        uint32_t owner=0;
        if(!sfd_u(sfd.image+0xA96EEAC,&owner) || GetCurrentThreadId()!=owner ||
           !sfd.callbacks.context || !sfd.callbacks.context())sfd.error=4;
        else {
            AccountBarSearch *search=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*search));
            if(!search)sfd.error=3;
            else {
                search->base=sfd.image;search->read=sfd_read_word;
                search->garage=1;search->page_type=0x713E160;
                int found=account_bar_locate(search);uintptr_t page=search->bar;
                int incomplete=search->failed;HeapFree(GetProcessHeap(),0,search);
                if(incomplete)sfd.error=6;
                else if(found) {
                    if(!sfd_receiver(page))sfd.error=5;
                    else {
                        /* Native registry mutations and this retain are serialized
                         * by this proven UI owner thread. Never retain on worker. */
                        ++*(volatile uint32_t *)(page+8);
                        if(!sfd.retired && sfd.callbacks.live()==1 && sfd.callbacks.context()) {
                            sfd.error=0;
                            (void)STARTUP_FLOW_DISPATCH_TICK(sfd.image,(void *)page,1,&sfd.flow,sfd.callbacks.publish,sfd.callbacks.before_continue);
                            if(sfd.callbacks.publish)sfd.callbacks.publish(&sfd.flow);
                        }
                        sfd_release(page); /* No page access after owner-thread release. */
                    }
                } else sfd.error=0; /* No splash page yet/already detached is normal. */
            }
        }
    }
    InterlockedExchange(&sfd.entered,0);
    InterlockedExchange(&sfd.pending,0);
    InterlockedDecrement(&sfd.active);
}
static const void *sfd_type(StartupDispatchWork *work) {(void)work;return &sfd_type;}
static void sfd_destroy(StartupDispatchWork *work,unsigned char free_memory)
{
    if(free_memory) {
        HeapFree(GetProcessHeap(),0,work);
        InterlockedDecrement(&sfd.allocations);
    }
}
static const struct {
    StartupDispatchWork *(*clone)(StartupDispatchWork *,void *);
    void (*empty)(StartupDispatchWork *);void (*invoke)(StartupDispatchWork *);
    const void *(*type)(StartupDispatchWork *);void (*destroy)(StartupDispatchWork *,unsigned char);
} sfd_work_vtable={sfd_clone,sfd_empty,sfd_invoke,sfd_type,sfd_destroy};
static StartupDispatchWork *sfd_clone(StartupDispatchWork *source,void *buffer)
{
    (void)source;(void)buffer;
    StartupDispatchWork *copy=HeapAlloc(GetProcessHeap(),0,sizeof(*copy));
    if(copy) {copy->vtable=&sfd_work_vtable;InterlockedIncrement(&sfd.allocations);}
    else InterlockedExchange(&sfd.error,3);
    return copy;
}
static int startup_flow_dispatch_install(uintptr_t image,const StartupFlowDispatchCallbacks *callbacks)
{
    if(!image || !callbacks || !callbacks->live || !callbacks->context || !callbacks->publish ||
       sfd.retired || (sfd.image && sfd.image!=image)) {sfd.error=1;return 0;}
    if(sfd.installed)return 1;
    sfd.image=image;
    if(!sfd_ready()) {sfd.error=2;return 0;}
    HMODULE pinned=NULL;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        (const WCHAR *)(uintptr_t)sfd_invoke,&pinned)) {sfd.error=1;return 0;}
    sfd.callbacks=*callbacks;sfd.producer_thread=GetCurrentThreadId();MemoryBarrier();sfd.error=0;
    InterlockedExchange(&sfd.installed,1);return 1;
}
static int startup_flow_dispatch_queue(void)
{
    if(!sfd.installed || sfd.retired || !sfd.callbacks.live || sfd.callbacks.live()!=1)return 0;
    if(GetCurrentThreadId()!=sfd.producer_thread) {sfd.error=7;return 0;}
    /* A native canceled queue entry may destroy its final clone without invoke.
     * Only this serialized producer clears that terminal reservation; invoke
     * never competes with another producer preparing a new callable. */
    if(!startup_flow_dispatch_active() && !InterlockedCompareExchange(&sfd.allocations,0,0))
        InterlockedCompareExchange(&sfd.pending,0,1);
    if(!sfd_ready()) {sfd.error=2;return 0;}
    if(InterlockedCompareExchange(&sfd.pending,1,0))return 0;
    if(sfd.retired || sfd.callbacks.live()!=1) {InterlockedExchange(&sfd.pending,0);return 0;}
    /* Exact established NativeWork ABI, including inline source placement and
     * its function pointer at+38. Native code clones/owns all queued copies. */
    struct {
        StartupDispatchWork inline_work;unsigned char storage[0x30];StartupDispatchWork *work;
    } function={.inline_work={&sfd_work_vtable}};
    _Static_assert(offsetof(typeof(function),work)==0x38,"Native callable pointer offset");
    _Static_assert(sizeof(function)==0x40,"Native callable container size");
    function.work=&function.inline_work;
    ((void (*)(void *,unsigned char))(STARTUP_FLOW_DISPATCH_ADDRESS(0x38D2730)))(&function,0);
    return 1;
}
static int startup_flow_dispatch_retire(void)
{
    if(sfd.producer_thread && GetCurrentThreadId()!=sfd.producer_thread) {sfd.error=7;return 0;}
    InterlockedExchange(&sfd.retired,1);InterlockedExchange(&sfd.installed,0);
    if(!startup_flow_dispatch_active() && !InterlockedCompareExchange(&sfd.allocations,0,0))
        InterlockedExchange(&sfd.pending,0);
    /* Queued late work still destroys its native-owned copy, but performs no
     * game operations. Pinned code remains available even after this reports idle. */
    return !startup_flow_dispatch_pending() && !startup_flow_dispatch_active() &&
        !InterlockedCompareExchange(&sfd.allocations,0,0);
}
