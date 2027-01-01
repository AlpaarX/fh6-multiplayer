/* Explicit one-shot stock-model request override at the proven private module Update callback.
 * Only this retained module instance's vptr changes; code pages and original
 * vtable remain untouched. Native Update(self,float dt) is always forwarded.
 * Only request-owned independent parameters change; no SQL/garage/profile/input calls. DLL stays resident. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stddef.h>
#include "native/process_support.h"
#include "car_delivery_trial.h"
#include "car_cache_observer_guards.h"
#include "car_delivery_trial_guards.h"
#include "vehicles/remote_model.h"
static RemoteModelApi trial_api;
typedef void (*Update)(void *,float);
static uintptr_t image,module,control;
static uintptr_t private_vt[28]; /* COL followed by all27 native methods. */
static DeliveryTrialShared *shared;
static volatile LONG inflight,claimed,finished,retired,job_pending,phase,running;
static int installed,held;
static volatile LONG64 job_generation;
static BOOL read_at(uintptr_t at,void *value,SIZE_T n)
{ return at>=0x10000 && at<0x800000000000ULL && n<=4096 && read_exact(GetCurrentProcess(),at,value,n); }
static uintptr_t q(uintptr_t at) { uintptr_t v=0;read_at(at,&v,8);return v; }
static uint64_t utc_filetime(void) { FILETIME t;GetSystemTimeAsFileTime(&t);return ((uint64_t)t.dwHighDateTime<<32)|t.dwLowDateTime; }
static DWORD owner(void) { DWORD v=0;read_at(image+0xA96EEAC,&v,4);return v; }
static BOOL owner_context(void)
{
    return owner()==GetCurrentThreadId() && ((unsigned char(*)(void))(image+0x3D3CFE0))() &&
        ((void *(*)(unsigned))(image+0x3C60150))(1)==((void *(*)(void))(image+0x3D354D0))();
}
static BOOL locate(uintptr_t *object,uintptr_t *block,uint32_t *index)
{
    uintptr_t root=q(image+0xA882A18),context=root ? q(root+8):0;
    if(!context || q(context)!=image+0x6E100A0 || !read_at(image+0xA812D90,index,4) || *index>=1024)return FALSE;
    uintptr_t slots=q(context+0xE8),at=slots+*index*16ULL;
    *object=slots ? q(at):0;*block=slots ? q(at+8):0;
    return *object && *block && q(*object)==image+0x693C1B8 && q(at)==*object && q(at+8)==*block;
}
static BOOL hold_component(uintptr_t block)
{
    LONG strong=0,weak=0;uintptr_t vt=q(block);
    if(vt!=image+0x6A5A6B0 || q(vt)!=image+0x6DDEC0 || q(vt+8)!=image+0x41AE50 ||
       !read_at(block+8,&strong,4) || !read_at(block+12,&weak,4) || weak<=0 || weak>0x100000)return FALSE;
    for(unsigned i=0;i<8 && strong>0 && strong<0x100000;i++) {
        LONG observed=InterlockedCompareExchange((volatile LONG *)(block+8),strong+1,strong);
        if(observed==strong)return TRUE;strong=observed;
    }
    return FALSE;
}
static void release_component(void)
{
    if(!held)return;held=0;uintptr_t vt=q(control);
    if(InterlockedDecrement((volatile LONG *)(control+8))==0) {
        ((void (*)(void *))q(vt))((void *)control);
        if(InterlockedDecrement((volatile LONG *)(control+12))==0)((void (*)(void *))q(vt+8))((void *)control);
    }
    shared->component_released=1;
}
static BOOL code_guard(void)
{
    WCHAR path[2048];BYTE digest[32];image=(uintptr_t)GetModuleHandleW(L"forzahorizon6.exe");
    if(!image || !GetModuleFileNameW((HMODULE)image,path,2048) || !hash_file(path,digest) ||
       memcmp(digest,expected_digest,32) || !known_header(GetCurrentProcess(),image))return FALSE;
    for(unsigned i=0;i<28;i++)if(q(image+0x693C1B0+i*8)!=image+cache_original_vt_rvas[i])return FALSE;
    BYTE bytes[4096];
    for(unsigned i=0;i<sizeof(cache_code_guards)/sizeof(cache_code_guards[0]);i++) {
        const struct CacheCodeGuard *g=&cache_code_guards[i];
        if(g->size>sizeof(bytes) || !read_at(image+g->rva,bytes,g->size) || memcmp(bytes,g->bytes,g->size))return FALSE;
    }
    for(unsigned i=0;i<sizeof(trial_code_guards)/sizeof(trial_code_guards[0]);i++) {
        const struct TrialCodeGuard *g=&trial_code_guards[i];
        if(g->size>sizeof(bytes) || !read_at(image+g->rva,bytes,g->size) || memcmp(bytes,g->bytes,g->size))return FALSE;
    }
    return shared->expected_source==4147 && shared->target==342;
}
static uintptr_t pending_request(unsigned *group_offset)
{
    static const unsigned offsets[]={0xC0,0x148,0x1D0};
    for(unsigned i=0;i<3;i++) {
        uintptr_t vector=module+offsets[i]+0x60,span[3]={0};
        if(!read_at(vector,span,sizeof(span)) || (span[0]|span[1]|span[2])&7 ||
           span[1]<span[0] || span[2]<span[1] || span[2]-span[0]>64*8 || span[1]-span[0]>32*8)continue;
        for(uintptr_t at=span[0];at<span[1];at+=8) {
            InterlockedIncrement64((volatile LONG64 *)&shared->pending_entries);
            uintptr_t request=q(at);uint32_t status=99,group=99;unsigned char mode=0;
            if(!request || q(request)!=image+0x693FD40) { InterlockedIncrement64((volatile LONG64 *)&shared->excluded_vt);continue; }
            InterlockedIncrement64((volatile LONG64 *)&shared->pending_typed);
            uintptr_t params=q(request+0x10);uint32_t type=99,model=0;
            if(!read_at(request+0x50,&status,4) || !read_at(request+0x28,&mode,1) ||
               !read_at(request+0x2C,&group,4) || !params || !read_at(params+0x6B4,&type,4) || !read_at(params,&model,4))continue;
            shared->last_pending_request=request;shared->last_pending_parameters=params;
            shared->last_pending_model=model;shared->last_pending_type=type;shared->last_pending_mode=mode;
            shared->last_pending_group=group;shared->last_pending_status=status;
            if(status) { InterlockedIncrement64((volatile LONG64 *)&shared->excluded_status);continue; }
            InterlockedIncrement64((volatile LONG64 *)&shared->pending_status0);
            if(mode!=3) { InterlockedIncrement64((volatile LONG64 *)&shared->excluded_mode);continue; }
            if(group) { InterlockedIncrement64((volatile LONG64 *)&shared->excluded_group);continue; }
            if(type) { InterlockedIncrement64((volatile LONG64 *)&shared->excluded_type);continue; }
            if(q(at)!=request)continue;
            *group_offset=offsets[i];return request;
        }
    }
    return 0;
}
static BOOL current_component_matches(void)
{
    uintptr_t root=q(image+0xA882A18),context=root ? q(root+8):0;
    if(!context || q(context)!=image+0x6E100A0)return FALSE;
    uintptr_t slots=q(context+0xE8),at=slots+shared->component_index*16ULL;
    shared->current_module=slots ? q(at):0;
    return slots && shared->current_module==module && q(at+8)==control && q(module)==(uintptr_t)(private_vt+1);
}
static BOOL model_name_is(uintptr_t string)
{
    uint64_t size=0,capacity=0;char name[11]={0};
    if(!read_at(string+16,&size,8) || !read_at(string+24,&capacity,8) || size!=10 || capacity<size || capacity>1024)return FALSE;
    uintptr_t data=capacity<=15 ? string:q(string);
    return read_at(data,name,10) && !memcmp(name,"FER_F50_95",10);
}
static BOOL prepare_api(void)
{
    uintptr_t app=q(image+0xA82A8C0),hub=q(image+0xA8AC0C8),builder=app ? q(app+0x1D8):0,db=hub ? q(hub+0x160):0;
    if(!app || q(app)!=image+0x6572530 || !hub || q(hub)!=image+0x6572530 || !builder ||
       q(builder)!=image+0x64B1870 || q(image+0x64B1870+0x40)!=image+0x96CAD0 ||
       !db || q(db)!=image+0x6C944B0 || q(image+0x6C944B0+0x10)!=image+0x53FDB0 || q(image+0x6C944B0+0x18)!=image+0x53D500)return FALSE;
    trial_api=(RemoteModelApi){.builder=builder,.builder_vt=image+0x64B1870,.database_global=image+0xA8AC0C8,
        .name=(SpModelName)(image+0x96CAD0),.string_destroy=(SpDestroy)(image+0x4189F0),
        .assign=(SpStringAssign)(image+0x429840),.stock_upgrades=(SpDestroy)(image+0xBCC320),
        .stock_parts=(SpStockParts)(image+0x7EB190),.stock_data=(SpStockData)(image+0x4918610)};
    unsigned char name[32]={0};*(uint64_t *)(name+24)=15;
    trial_api.name((void *)builder,name,342);BOOL ok=model_name_is((uintptr_t)name);
    trial_api.string_destroy(name);return ok;
}
static void free_parameters(void *p)
{ ((SpDestroy)(image+0x2987B10))(p);((SpFree)(image+0x42E0D0))(p,0x6E0); }
static int replace_parameters(uintptr_t request)
{
    if(!current_component_matches() || !prepare_api())return 44;
    uintptr_t source=q(request+0x10);unsigned char original[0x6E0],before[0x6E0];
    if(!source || !read_at(source,original,sizeof(original)) || *(uint32_t *)original!=shared->expected_source ||
       *(uint32_t *)(original+0x6B4)!=0)return 40;
    shared->original_parameters=source;
    void *copy=((SpAlloc)(image+0x42E0B0))(0x6E0);if(!copy)return 41;
    ((SpCopy)(image+0x29849E0))(copy,(void *)source);shared->second_parameters=(uintptr_t)copy;
    memcpy(before,copy,sizeof(before));
    SpawnCommand command={0};command.requested_car_id=shared->target;command.remote_api=&trial_api;
    command.allocate=(SpAlloc)(image+0x42E0B0);
    int error=spawn_prepare_remote(&command,copy);
    if(error) { free_parameters(copy);return 100+error; }
    shared->name_ok=model_name_is((uintptr_t)copy+0x310) && model_name_is((uintptr_t)copy+0x330) &&
        !memcmp(command.resolved_model,"FER_F50_95",11);
    uintptr_t resource=q((uintptr_t)copy+0x298),resource_vt=resource ? q(resource):0;
    if(resource)read_at(resource+0x8C,&shared->resource_model,4);
    shared->resource_vt_rva=resource_vt>=image && resource_vt<image+0xB3C0000 ? resource_vt-image:0;
    /* Native4914D00 acquires/releases the SRWLOCK at wrapper+0 and
     * stores the retained resource at wrapper+8. It constructs resourceVT6F91918.
     * 6577FA0 belongs to the temporary stack callback, never this lock. */
    shared->resource_lock=q((uintptr_t)copy+0x290);
    shared->resource_ok=shared->resource_lock==0 && shared->resource_model==342 && resource_vt==image+0x6F91918;
    shared->source_unchanged=!memcmp((void *)source,original,sizeof(original));
    shared->nonmodel_preserved=!memcmp((unsigned char *)copy+0x2E8,before+0x2E8,0x310-0x2E8) &&
        !memcmp((unsigned char *)copy+0x350,before+0x350,0x6E0-0x350);
    memcpy(&shared->role_word_before,before+0x304,2);memcpy(&shared->role_word_after,(unsigned char *)copy+0x304,2);
    memcpy(&shared->role_dword_before,before+0x308,4);memcpy(&shared->role_dword_after,(unsigned char *)copy+0x308,4);
    if(!shared->name_ok || !shared->resource_ok || !shared->source_unchanged || !shared->nonmodel_preserved ||
       *(uint32_t *)copy!=342 || *(uint32_t *)((unsigned char *)copy+0x6B4)!=0) { free_parameters(copy);return 42; }
    uint32_t status=99;read_at(request+0x50,&status,4);
    if(status || retired || q(request)!=image+0x693FD40 ||
       InterlockedCompareExchangePointer((void *volatile *)(request+0x10),copy,(void *)source)!=(void *)source) {
        free_parameters(copy);return 43;
    }
    shared->swapped=1;free_parameters((void *)source);shared->old_freed=1;return 0;
}
static void observe_update(void *self,float dt)
{
    InterlockedIncrement(&inflight);InterlockedIncrement64((volatile LONG64 *)&shared->updates);
    DWORD tid=GetCurrentThreadId(),expected=owner();uintptr_t request=0;unsigned offset=0;
    shared->update_thread=tid;shared->expected_owner=expected;
    if(tid!=expected)InterlockedIncrement64((volatile LONG64 *)&shared->wrong_thread);
    else if((uintptr_t)self==module && !InterlockedCompareExchange(&retired,0,0)) {
        InterlockedIncrement64((volatile LONG64 *)&shared->owner_updates);
        if(current_component_matches()) {
            InterlockedIncrement64((volatile LONG64 *)&shared->module_matches);
            if(!InterlockedCompareExchange(&claimed,0,0))request=pending_request(&offset);
        } else InterlockedIncrement64((volatile LONG64 *)&shared->module_mismatches);
        if(request && InterlockedCompareExchange(&claimed,1,0)==0) {
            uintptr_t vt=q(request);
            if(q(vt+0x10)==image+0x8A8690 && q(vt+0x18)==image+0x8A3540) {
                ((void (*)(void *))(image+0x8A8690))((void *)request);
                shared->request=request;shared->request_vt_rva=vt-image;shared->parameters=q(request+0x10);
                shared->group_offset=offset;shared->mode=3;shared->group=0;shared->status_before=0;
                memcpy(&shared->dt_bits,&dt,4);
                if(read_at(shared->parameters,&shared->model,4))shared->reads|=1;
                if(read_at(shared->parameters+0x6B4,&shared->request_type,4))shared->reads|=2;
                shared->prepare_error=replace_parameters(request);
            } else { request=0;shared->error=7;InterlockedExchange(&finished,1); }
        } else request=0;
    }
    ((Update)(image+0x19E0D30))(self,dt);
    if(request) {
        if(read_at(request+0x50,&shared->status_after,4))shared->reads|=4;
        uintptr_t params=q(request+0x10);
        if(params==(shared->swapped ? shared->second_parameters:shared->parameters))shared->reads|=8;
        if(read_at(params,&shared->model_after,4))shared->reads|=16;
        if(read_at(params+0x6B4,&shared->type_after,4))shared->reads|=32;
        ((void (*)(void *))(image+0x8A3540))((void *)request);
        shared->captured_ms=GetTickCount64();shared->captured_utc=utc_filetime();MemoryBarrier();shared->status=2;InterlockedExchange(&finished,1);
    }
    InterlockedDecrement(&inflight);
}
typedef struct Work { const void *vtable;LONG64 generation; } Work;
typedef struct QueuedWork { Work inline_work;unsigned char storage[0x28];Work *work; } QueuedWork;
_Static_assert(offsetof(QueuedWork,work)==0x38,"Native std::function work pointer offset");
static Work *clone_work(Work *,void *);
static void noop(Work *w) { (void)w; }
static void invoke_work(Work *w)
{
    if(w->generation!=InterlockedCompareExchange64(&job_generation,0,0) || InterlockedCompareExchange(&job_pending,2,1)!=1)return;
    if(!owner_context()) { shared->error=2;goto done; }
    if(phase==1) {
        if(retired)goto done;
        uintptr_t object=0,block=0;uint32_t index=0;
        if(!prepare_api() || !locate(&object,&block,&index) || !hold_component(block)) { shared->error=3;goto done; }
        module=object;control=block;held=1;
        uintptr_t again=0,other=0;uint32_t check=0;
        if(!locate(&again,&other,&check) || again!=module || other!=control || check!=index) {
            release_component();shared->error=3;goto done;
        }
        for(unsigned i=0;i<28;i++)private_vt[i]=image+cache_original_vt_rvas[i];
        private_vt[1+0x90/8]=(uintptr_t)observe_update;
        MemoryBarrier();
        if(InterlockedCompareExchangePointer((void *volatile *)module,private_vt+1,(void *)(image+0x693C1B8))!=(void *)(image+0x693C1B8)) {
            release_component();shared->error=4;goto done;
        }
        installed=1;shared->module=module;shared->module_vt_rva=0x693C1B8;
        shared->control_block=control;shared->component_index=index;shared->install_thread=GetCurrentThreadId();
        shared->expected_owner=owner();shared->private_table_retained=1;shared->installed_ms=GetTickCount64();shared->installed_utc=utc_filetime();MemoryBarrier();shared->status=1;
    } else {
        /* Busy is retried by the worker with a bounded number of owner jobs. */
        if(InterlockedCompareExchange(&inflight,0,0))goto done;
        if(installed) {
            void *previous=InterlockedCompareExchangePointer((void *volatile *)module,(void *)(image+0x693C1B8),private_vt+1);
            if(previous!=private_vt+1 && previous!=(void *)(image+0x693C1B8)) { shared->error=5;goto done; }
            if(q(module)!=image+0x693C1B8) { shared->error=5;goto done; }
            installed=0;
        }
        shared->restore_thread=GetCurrentThreadId();release_component();shared->restored_ms=GetTickCount64();shared->restored_utc=utc_filetime();MemoryBarrier();shared->restored=1;
    }
done:
    MemoryBarrier();InterlockedExchange(&job_pending,0);
}
static const void *work_type(Work *w) { (void)w;return &work_type; }
static void destroy_work(Work *w,unsigned char free_memory)
{ if(free_memory)HeapFree(GetProcessHeap(),0,w); }
static const struct {
    Work *(*clone)(Work *,void *);void (*empty)(Work *);void (*invoke)(Work *);
    const void *(*type)(Work *);void (*destroy)(Work *,unsigned char);
} work_table={clone_work,noop,invoke_work,work_type,destroy_work};
static Work *clone_work(Work *w,void *buffer)
{ (void)buffer;Work *copy=HeapAlloc(GetProcessHeap(),0,sizeof(*copy));if(copy) { copy->vtable=&work_table;copy->generation=w->generation; }return copy; }
static void enqueue_owner_job(LONG next_phase)
{
    phase=next_phase;LONG64 generation=InterlockedIncrement64(&job_generation);InterlockedExchange(&job_pending,1);
    QueuedWork function={.inline_work={&work_table,generation}};
    function.work=&function.inline_work;
    ((void (*)(void *,unsigned char))(image+0x38D2730))(&function,0);
}
static DWORD WINAPI worker(void *unused)
{
    (void)unused;WCHAR name[96];swprintf(name,96,L"Local\\FH6CarDeliveryTrialV2-%lu",GetCurrentProcessId());
    HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
    if(!shared || shared->magic!=DELIVERY_TRIAL_MAGIC || shared->bytes!=sizeof(*shared)) { InterlockedExchange(&running,0);return 1; }
    if(!code_guard()) { shared->error=1;shared->status=4;InterlockedExchange(&running,0);return 1; }
    enqueue_owner_job(1);ULONGLONG start=GetTickCount64();
    while(job_pending && GetTickCount64()-start<10000)Sleep(10);
    if(job_pending) { InterlockedExchange(&retired,1);shared->error=6;shared->status=4;InterlockedExchange(&running,0);return 1; }
    if(shared->error || !installed) { shared->status=4;InterlockedExchange(&running,0);return 1; }
    start=GetTickCount64();
    while(!finished && !shared->wrong_thread && GetTickCount64()-start<DELIVERY_TRIAL_SECONDS*1000ULL &&
          shared->heartbeat && GetTickCount64()-shared->heartbeat<3000)Sleep(20);
    InterlockedExchange(&retired,1);
    for(unsigned attempt=0;attempt<10 && !shared->restored;attempt++) {
        if(!inflight) {
            enqueue_owner_job(2);ULONGLONG queued=GetTickCount64();
            while(job_pending && GetTickCount64()-queued<1000)Sleep(10);
            if(job_pending)break;
        }
        if(shared->error)break;Sleep(50);
    }
    shared->inflight=InterlockedCompareExchange(&inflight,0,0);
    if(shared->wrong_thread && !shared->error)shared->error=8;
    if(!shared->restored && !shared->error)shared->error=6;
    MemoryBarrier();shared->status=shared->restored && !shared->inflight ? 3:4;
    /* Code, cloned table and mapped report intentionally remain resident. No
     * unload/free race with a dispatch already resolved before restoration. */
    InterlockedExchange(&running,0);return 0;
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,void *reserved)
{
    (void)reserved;
    if(reason==DLL_PROCESS_ATTACH && !InterlockedCompareExchange(&running,1,0)) {
        DisableThreadLibraryCalls(instance);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t);
    }
    return TRUE;
}
