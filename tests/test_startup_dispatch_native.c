/* Actual dispatcher lifecycle on an isolated Win32 UI-thread fixture.
 * No FH6 executable/process/prefix, native game call or game memory is accessed. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "startup/startup_flow_native.h"
static int fixture_read(uintptr_t,void *,SIZE_T);
static uintptr_t fixture_address(uintptr_t);
static int fixture_tick(uintptr_t,void *,int,StartupFlowState *,void (*)(const StartupFlowState *),int (*)(void *));
#define STARTUP_FLOW_DISPATCH_READ(at,out,bytes) fixture_read((at),(out),(bytes))
#define STARTUP_FLOW_DISPATCH_ADDRESS(rva) fixture_address(rva)
#define STARTUP_FLOW_DISPATCH_TICK(...) fixture_tick(__VA_ARGS__)
#include "startup/startup_flow_dispatch_native.h"
#include "account_bar_memory_fixture.h"

#define BASE UINT64_C(0x140000000)
static volatile LONG checks;
static DWORD ui_thread,reported_owner,post_thread,release_thread;
static HANDLE request_event,done_event,stop_event,ready_event,entered_event,release_event,thread_handle;
static unsigned char page[0x800];
static int lease=1,context_ok=1,corrupt_head,context_drop,context_revoke,drop_page_owner,block_tick,reenter_tick,invoke_mode;
static unsigned posts,actions,publishes,contexts,prepares,releases,page_reads;
static StartupDispatchWork *queued,*held_cleanup,*active_work;
static void check_at(int condition,unsigned line)
{
    InterlockedIncrement(&checks);
    if(!condition) {printf("startup dispatcher fixture FAILED line %u\n",line);fflush(NULL);ExitProcess(2);}
}
#define check(x) check_at(!!(x),__LINE__)
static uint32_t refs(void) {return *(uint32_t *)(page+8);}
static void replace(uintptr_t at,uint64_t value)
{
    for(unsigned i=0;i<words;i++)if(memory[i].address==at) {memory[i].value=value;return;}
    check(words<sizeof(memory)/sizeof(memory[0]));put(at,value);
}
static void metadata(void)
{
    fixture(BASE,(uintptr_t)page);
    put(BASE+0x706D100,0x10);
    replace(0xC0000,BASE+0x707CEA8);
    put(0xEFFF0,BASE+0x6C174B0);
    put(BASE+0xAA25C40,0x150000);put(0x150000,BASE+0x6C39EE0);put(0x150028,0x160000);
    put(0x160000,BASE+0x6D5E5A0);put(0x1600B0,0x170000);put(0x160040,0x180000);
    put(0x160048,UINT64_C(0x0000000200000004)); /* capacity4/count2 */
    memset(page,0,sizeof(page));*(uintptr_t *)page=BASE+0x713E160;*(uint32_t *)(page+8)=1;
    *(uintptr_t *)(page+0x470)=0xF0000;*(uintptr_t *)(page+0x478)=0xEFFF0;
}
static int fixture_read(uintptr_t at,void *out,SIZE_T bytes)
{
    /* Only explicit fixture metadata and this local page are readable. */
    if(at>=(uintptr_t)page && at-(uintptr_t)page<=sizeof(page) && bytes<=sizeof(page)-(at-(uintptr_t)page)) {
        ++page_reads;memcpy(out,(void *)at,bytes);return 1;
    }
    if(at==BASE+0xA96EEAC && bytes==4) {memcpy(out,&reported_owner,4);return 1;}
    static const struct {uintptr_t rva;unsigned char head[16];} code[]={
        {0x38D2730,{0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x10,0x49,0x89,0x4b,0x08,0x57,0x48,0x83,0xec,0x60}},
        {0x301CBF0,{0x48,0x89,0x4c,0x24,0x08,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x70,0x48}},
        {0xA6B2F0,{0x48,0x8b,0x41,0x28,0xc3,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
        {0x3AD4980,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
        {0x441840,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xf2,0x38,0x82,0x03,0x48,0x85}}
    };
    for(unsigned i=0;i<sizeof(code)/sizeof(code[0]);i++)if(at==BASE+code[i].rva && bytes==16) {
        memcpy(out,code[i].head,16);if(corrupt_head && !i)((unsigned char *)out)[0]^=1;return 1;
    }
    for(unsigned i=0;i<words;i++)if(memory[i].address==at && bytes<=8) {
        memcpy(out,&memory[i].value,bytes);return 1;
    }
    return 0;
}
static int fresh(void) {return lease;}
static int context(void)
{
    ++contexts;
    if(context_revoke && contexts==1)lease=0;
    return context_ok && (!context_drop || contexts==1);
}
static void publish(const StartupFlowState *state)
{check(state==&sfd.flow && GetCurrentThreadId()==ui_thread);++publishes;}
static int prepare(void *receiver)
{check(receiver==page && refs()==2 && GetCurrentThreadId()==ui_thread);++prepares;return 1;}
static int fixture_tick(uintptr_t image,void *receiver,int live,StartupFlowState *state,
                        void (*trace)(const StartupFlowState *),int (*before)(void *))
{
    check(image==BASE && receiver==page && live==1 && state==&sfd.flow);
    check(GetCurrentThreadId()==ui_thread && refs()==2 && trace==publish && before==prepare);
    ++actions;
    if(reenter_tick) {
        sfd_invoke(active_work);
        check(actions==1 && startup_flow_dispatch_pending()==1 && startup_flow_dispatch_active()==1);
    }
    if(before)check(before(receiver));
    if(block_tick) {
        SetEvent(entered_event);check(WaitForSingleObject(release_event,3000)==WAIT_OBJECT_0);
    }
    if(drop_page_owner)--*(uint32_t *)(page+8);
    return 1;
}
static void fixture_release(void *receiver)
{
    check(receiver==page && refs()==0 && GetCurrentThreadId()==ui_thread);
    ++releases;release_thread=GetCurrentThreadId();memset(page,0xDD,sizeof(page));
}
static void native_post(void *container,unsigned char immediate)
{
    check(!immediate && GetCurrentThreadId()==sfd.producer_thread);
    check(!queued && refs()==1);post_thread=GetCurrentThreadId();++posts;
    StartupDispatchWork **source=(StartupDispatchWork **)((unsigned char *)container+0x38);
    check(*source==container && (*source)->vtable==&sfd_work_vtable);
    /* Native38D2730/301CBF0/wrapper clone cascade, with one final queued copy.
     * No source retains a UI object or runs work synchronously on producer. */
    StartupDispatchWork *a=sfd_clone(*source,NULL),*b=sfd_clone(a,NULL),*c=sfd_clone(b,NULL);
    check(a && b && c && sfd.allocations>=3);
    sfd_destroy(*source,0);sfd_destroy(a,1);sfd_destroy(b,1);*source=NULL;queued=c;
}
static uintptr_t fixture_address(uintptr_t rva)
{
    if(rva==0x38D2730)return (uintptr_t)native_post;
    if(rva==0x441840)return (uintptr_t)fixture_release;
    check(0);return 0;
}
static DWORD WINAPI ui_run(void *unused)
{
    (void)unused;SetEvent(ready_event);
    HANDLE waits[2]={request_event,stop_event};
    for(;;) {
        DWORD result=WaitForMultipleObjects(2,waits,FALSE,INFINITE);
        if(result==WAIT_OBJECT_0+1)return 0;
        check(result==WAIT_OBJECT_0 && queued);
        StartupDispatchWork *work=queued;queued=NULL;active_work=work;
        if(invoke_mode!=2)sfd_invoke(work); /*2 is canceled without invoke. */
        active_work=NULL;
        if(invoke_mode==1)held_cleanup=work;else sfd_destroy(work,1);
        SetEvent(done_event);
    }
}
static void deliver(int mode,int wait)
{
    check(queued!=NULL);invoke_mode=mode;ResetEvent(done_event);SetEvent(request_event);
    if(wait)check(WaitForSingleObject(done_event,3000)==WAIT_OBJECT_0);
}
static void reset(void)
{
    check(!queued && !held_cleanup && !sfd.allocations && !sfd.active);
    memset(&sfd,0,sizeof(sfd));metadata();reported_owner=ui_thread;
    lease=context_ok=1;corrupt_head=context_drop=context_revoke=drop_page_owner=block_tick=reenter_tick=0;
    posts=actions=publishes=contexts=prepares=releases=page_reads=0;release_thread=post_thread=0;
    ResetEvent(entered_event);ResetEvent(release_event);
}
static void install(void)
{
    StartupFlowDispatchCallbacks cb={fresh,context,publish,prepare};
    check(startup_flow_dispatch_install(BASE,&cb));
    check(sfd.installed && sfd.producer_thread==GetCurrentThreadId() && sfd.error==0);
}
static void initialized_dispatcher_contract(void)
{
    reset();StartupFlowDispatchCallbacks cb={fresh,context,publish,prepare};
    check(!startup_flow_dispatch_install(BASE,NULL) && sfd.error==1);
    reported_owner=0;check(!startup_flow_dispatch_install(BASE,&cb) && sfd.error==2);
    reported_owner=ui_thread;replace(0x150000,BASE+0x6C39EE8);
    check(!startup_flow_dispatch_install(BASE,&cb));replace(0x150000,BASE+0x6C39EE0);
    replace(0x1600B0,0);check(!startup_flow_dispatch_install(BASE,&cb));replace(0x1600B0,0x170000);
    replace(0x160048,UINT64_C(0x0000000500000004));check(!startup_flow_dispatch_install(BASE,&cb));
    replace(0x160048,UINT64_C(0x0000000200000004));corrupt_head=1;
    check(!startup_flow_dispatch_install(BASE,&cb));corrupt_head=0;install();
    check(!startup_flow_dispatch_install(BASE+0x1000,&cb) && sfd.error==1);
    check(startup_flow_dispatch_retire());
}
static void ordinary_owner_execution(void)
{
    reset();install();check(startup_flow_dispatch_queue());
    check(posts==1 && post_thread!=ui_thread && actions==0 && refs()==1 && sfd.allocations==1);
    check(startup_flow_dispatch_pending() && !startup_flow_dispatch_active());
    check(!startup_flow_dispatch_queue() && posts==1);deliver(0,1);
    check(actions==1 && prepares==1 && publishes==1 && refs()==1 && contexts==2);
    check(!sfd.allocations && !sfd.pending && !sfd.active && !releases);
    check(startup_flow_dispatch_retire());
    check(!startup_flow_dispatch_queue() && posts==1);
    StartupFlowDispatchCallbacks cb={fresh,context,publish,prepare};
    check(!startup_flow_dispatch_install(BASE,&cb) && sfd.error==1);
}
static void lease_and_context_refusals(void)
{
    reset();install();lease=0;check(!startup_flow_dispatch_queue() && !posts && !page_reads);
    lease=-1;check(!startup_flow_dispatch_queue() && !posts);lease=1;
    check(startup_flow_dispatch_queue());unsigned reads=page_reads;lease=0;deliver(0,1);
    check(!actions && !contexts && page_reads==reads && refs()==1 && !sfd.pending && !sfd.allocations);
    reset();install();check(startup_flow_dispatch_queue());reported_owner=GetCurrentThreadId();reads=page_reads;deliver(0,1);
    check(sfd.error==4 && !actions && !contexts && page_reads==reads && refs()==1);
    reset();install();check(startup_flow_dispatch_queue());context_ok=0;reads=page_reads;deliver(0,1);
    check(sfd.error==4 && !actions && contexts==1 && page_reads==reads && refs()==1);
    reset();install();check(startup_flow_dispatch_queue());context_drop=1;deliver(0,1);
    check(!actions && refs()==1 && contexts==2 && !sfd.allocations && !sfd.pending);
    reset();install();check(startup_flow_dispatch_queue());context_revoke=1;deliver(0,1);
    check(!actions && refs()==1 && contexts==1 && !sfd.allocations && !sfd.pending);
    reset();install();replace(0x1600B0,0);
    check(!startup_flow_dispatch_queue() && !posts && !sfd.allocations && sfd.error==2);
    reset();install();check(startup_flow_dispatch_queue());*(uint32_t *)(page+8)=0;deliver(0,1);
    check(sfd.error==5 && !actions && !releases && !sfd.pending && !sfd.allocations && !refs());
    reset();install();check(startup_flow_dispatch_queue());replace(0xEFFF0,BASE+0x6C174B8);deliver(0,1);
    check(sfd.error==6 && !actions && !releases && !sfd.pending && !sfd.allocations && refs()==1);
}
static DWORD WINAPI wrong_producer(void *unused)
{
    (void)unused;check(!startup_flow_dispatch_queue());check(!startup_flow_dispatch_retire());return 0;
}
static void canceled_and_overlapped_cleanup(void)
{
    reset();install();check(startup_flow_dispatch_queue());deliver(2,1);
    check(sfd.pending==1 && !sfd.allocations && !actions);
    HANDLE wrong=CreateThread(NULL,0,wrong_producer,NULL,0,NULL);check(wrong);
    check(WaitForSingleObject(wrong,3000)==WAIT_OBJECT_0);CloseHandle(wrong);
    check(sfd.error==7 && sfd.pending==1 && !sfd.retired && posts==1);
    check(startup_flow_dispatch_queue() && posts==2);deliver(0,1);
    check(actions==1 && !sfd.pending && !sfd.allocations);check(startup_flow_dispatch_retire());
    reset();install();check(startup_flow_dispatch_queue());deliver(1,1);
    check(held_cleanup && !sfd.pending && !sfd.active && sfd.allocations==1);
    check(startup_flow_dispatch_queue() && posts==2 && sfd.allocations==2 && sfd.pending==1);
    sfd_destroy(held_cleanup,1);held_cleanup=NULL;
    check(sfd.allocations==1 && sfd.pending==1 && !startup_flow_dispatch_queue());
    deliver(0,1);check(actions==2 && !sfd.allocations && !sfd.pending);check(startup_flow_dispatch_retire());
}
static void retirement_and_owner_release(void)
{
    reset();install();check(startup_flow_dispatch_queue());check(!startup_flow_dispatch_retire());
    check(sfd.retired && !sfd.installed && sfd.pending && sfd.allocations==1);
    unsigned reads=page_reads;deliver(0,1);
    check(!actions && !contexts && page_reads==reads && refs()==1 && !sfd.pending && !sfd.allocations);
    check(startup_flow_dispatch_retire() && !startup_flow_dispatch_queue());
    reset();install();check(startup_flow_dispatch_queue());deliver(2,1);
    check(sfd.pending && !sfd.allocations);check(startup_flow_dispatch_retire() && !sfd.pending);
    reset();install();block_tick=1;check(startup_flow_dispatch_queue());deliver(0,0);
    check(WaitForSingleObject(entered_event,3000)==WAIT_OBJECT_0);
    check(sfd.active==1 && actions==1 && refs()==2 && !startup_flow_dispatch_retire());
    lease=0;SetEvent(release_event);check(WaitForSingleObject(done_event,3000)==WAIT_OBJECT_0);
    check(startup_flow_dispatch_retire() && refs()==1 && !sfd.allocations && !sfd.pending && !sfd.active);
    reset();install();drop_page_owner=1;check(startup_flow_dispatch_queue());deliver(0,1);
    check(releases==1 && release_thread==ui_thread && page[0]==0xDD && !sfd.allocations);
    check(startup_flow_dispatch_retire());
    reset();install();reenter_tick=1;check(startup_flow_dispatch_queue());deliver(0,1);
    check(actions==1 && refs()==1 && !sfd.pending && !sfd.active && !sfd.allocations);
    check(startup_flow_dispatch_retire());
}
void entry(void)
{
    request_event=CreateEventW(NULL,FALSE,FALSE,NULL);done_event=CreateEventW(NULL,FALSE,FALSE,NULL);
    stop_event=CreateEventW(NULL,TRUE,FALSE,NULL);ready_event=CreateEventW(NULL,FALSE,FALSE,NULL);
    entered_event=CreateEventW(NULL,FALSE,FALSE,NULL);release_event=CreateEventW(NULL,FALSE,FALSE,NULL);
    check(request_event && done_event && stop_event && ready_event && entered_event && release_event);
    thread_handle=CreateThread(NULL,0,ui_run,NULL,0,&ui_thread);check(thread_handle);
    check(WaitForSingleObject(ready_event,3000)==WAIT_OBJECT_0 && ui_thread!=GetCurrentThreadId());
    initialized_dispatcher_contract();ordinary_owner_execution();lease_and_context_refusals();
    canceled_and_overlapped_cleanup();retirement_and_owner_release();
    SetEvent(stop_event);check(WaitForSingleObject(thread_handle,3000)==WAIT_OBJECT_0);
    CloseHandle(thread_handle);CloseHandle(request_event);CloseHandle(done_event);CloseHandle(stop_event);
    CloseHandle(ready_event);CloseHandle(entered_event);CloseHandle(release_event);
    printf("startup dispatcher actual-header lifecycle PASS (%lu checks); no game access\n",(unsigned long)checks);
    fflush(NULL);ExitProcess(0);
}
