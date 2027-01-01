/* FAILED INLINE PROTOTYPE: PID530200 exited after arming with zero calls.
 * Cause unknown; do not inject/retry this code-entry hook.
 * Diagnostic only: original six arguments are forwarded unchanged. No model,
 * descriptor, garage, save, selection or game-input writes. The one entry hook
 * is restored by a separate worker; DLL and trampoline stay resident. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include "native/process_support.h"
#include "car_delivery_probe.h"
#include "vendor/minhook/include/MinHook.h"
typedef void **(*RequestCar)(void *,void **,const void *,unsigned char,uint32_t,const void *);
static RequestCar original;
static uintptr_t image;
static DeliveryProbeShared *shared;
static volatile LONG inflight,claimed,finished;
static const BYTE expected_code[]={
    0x48,0x89,0x54,0x24,0x10,0x53,0x48,0x83,0xec,0x50,0x33,0xc0,0x48,0x8b,0xda,0x66,
    0x89,0x44,0x24,0x68,0x88,0x44,0x24,0x6a,0x48,0x8b,0x84,0x24,0x88,0x00,0x00,0x00,
    0x48,0x89,0x44,0x24,0x30,0x8b,0x84,0x24,0x80,0x00,0x00,0x00,0x89,0x44,0x24,0x28,
    0x44,0x88,0x4c,0x24,0x20,0x4c,0x8d,0x4c,0x24,0x68,0xe8,0x21,0xfe,0xff,0xff,0x48,
    0x8b,0xc3,0x48,0x83,0xc4,0x50,0x5b,0xc3};
static BOOL sample(uintptr_t at,void *out,SIZE_T n)
{ return at>=0x10000 && at<0x800000000000ULL && n<=8 && read_exact(GetCurrentProcess(),at,out,n); }
static uint64_t type_rva(uintptr_t object)
{ uint64_t vt=0;return sample(object,&vt,8) && vt>=image && vt<image+0xB3C0000 ? vt-image:0; }
__attribute__((noinline)) static void **observe(void *manager,void **out,const void *parameters,
                                              unsigned char mode,uint32_t group,const void *label)
{
    uintptr_t caller=(uintptr_t)__builtin_return_address(0);
    InterlockedIncrement(&inflight);
    InterlockedIncrement64((volatile LONG64 *)&shared->raw_calls);
    BOOL capture=caller==image+0x4745477 && mode==3 && group==0 &&
                 InterlockedCompareExchange(&claimed,1,0)==0;
    if(capture) {
        shared->caller_rva=caller-image;shared->manager=(uintptr_t)manager;
        shared->manager_vt_rva=type_rva((uintptr_t)manager);shared->parameters=(uintptr_t)parameters;
        shared->out_address=(uintptr_t)out;shared->label_address=(uintptr_t)label;
        shared->thread_id=GetCurrentThreadId();shared->mode=mode;shared->group=group;
        if(sample(image+0xA96EEAC,&shared->owner_thread,4))shared->read_mask|=256;
        if(sample((uintptr_t)parameters,&shared->model_before,4))shared->read_mask|=1;
        if(sample((uintptr_t)parameters+0x6B4,&shared->type_before,4))shared->read_mask|=2;
    }
    void **result=original(manager,out,parameters,mode,group,label);
    if(capture) {
        shared->returned=(uintptr_t)result;shared->return_matches_out=result==out;
        if(sample((uintptr_t)parameters,&shared->model_after,4))shared->read_mask|=4;
        if(sample((uintptr_t)parameters+0x6B4,&shared->type_after,4))shared->read_mask|=8;
        if(sample((uintptr_t)out,&shared->out_request,8)) {
            shared->read_mask|=16;shared->request_vt_rva=type_rva(shared->out_request);
            if(sample(shared->out_request+0x10,&shared->copied_parameters,8)) {
                shared->read_mask|=32;
                if(sample(shared->copied_parameters,&shared->copied_model,4))shared->read_mask|=64;
                if(sample(shared->copied_parameters+0x6B4,&shared->copied_type,4))shared->read_mask|=128;
            }
        }
        MemoryBarrier();shared->status=2;InterlockedExchange(&finished,1);
    }
    InterlockedDecrement(&inflight);
    return result;
}
static BOOL guard(void)
{
    HMODULE game=GetModuleHandleW(L"forzahorizon6.exe");WCHAR path[2048];BYTE digest[32],code[sizeof(expected_code)];
    if(!game || !GetModuleFileNameW(game,path,2048) || !hash_file(path,digest) || memcmp(digest,expected_digest,32))return FALSE;
    image=(uintptr_t)game;
    return known_header(GetCurrentProcess(),image) &&
        read_exact(GetCurrentProcess(),image+0x19E5C20,code,sizeof(code)) && !memcmp(code,expected_code,sizeof(code));
}
static DWORD WINAPI worker(void *unused)
{
    (void)unused;WCHAR name[96];swprintf(name,96,L"Local\\FH6DeliveryProbe-%lu",GetCurrentProcessId());
    HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
    if(!shared || shared->magic!=DELIVERY_PROBE_MAGIC || shared->bytes!=sizeof(*shared))return 1;
    if(!guard()) { shared->error=1;shared->status=4;return 1; }
    void *target=(void *)(image+0x19E5C20);MH_STATUS mh=MH_Initialize();
    if(mh!=MH_OK) { shared->error=100+mh;shared->status=4;return 1; }
    mh=MH_CreateHook(target,(void *)observe,(void **)&original);
    if(mh!=MH_OK) { shared->error=200+mh;shared->status=4;return 1; }
    /* Guard again immediately before the sole executable-entry mutation. */
    BYTE code[sizeof(expected_code)];
    if(!read_exact(GetCurrentProcess(),(uintptr_t)target,code,sizeof(code)) || memcmp(code,expected_code,sizeof(code))) {
        shared->error=2;shared->status=4;return 1;
    }
    mh=MH_EnableHook(target);
    if(mh!=MH_OK) { shared->error=300+mh;shared->status=4;return 1; }
    shared->status=1;ULONGLONG start=GetTickCount64();
    while(!InterlockedCompareExchange(&finished,0,0) && GetTickCount64()-start<DELIVERY_PROBE_SECONDS*1000ULL &&
          shared->heartbeat && GetTickCount64()-shared->heartbeat<3000)Sleep(20);
    /* No hook removal/free: another thread may already be entering our wrapper.
     * Disabling stops future entry; the trampoline remains valid for all calls. */
    mh=MH_DisableHook(target);
    if(mh!=MH_OK) { shared->error=400+mh;shared->status=4;return 1; }
    start=GetTickCount64();
    while(InterlockedCompareExchange(&inflight,0,0) && GetTickCount64()-start<10000)Sleep(10);
    shared->inflight=InterlockedCompareExchange(&inflight,0,0);
    if(shared->inflight || !read_exact(GetCurrentProcess(),(uintptr_t)target,code,sizeof(code)) || memcmp(code,expected_code,sizeof(code))) {
        shared->error=3;shared->status=4;return 1;
    }
    MemoryBarrier();shared->status=3;
    /* Shared view stays mapped with the resident detour/trampoline, including
     * rare threads that were at the patched entry when disable suspended them. */
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,void *reserved)
{
    (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(instance);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }
    return TRUE;
}
