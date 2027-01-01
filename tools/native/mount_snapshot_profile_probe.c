/* One native-owner callback profiles registry snapshots; never mutates mounts or UI. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include "native/process_support.h"
#include "mount_snapshot_profile_probe.h"
_Static_assert(sizeof(MountSnapshotProfileShared)==240,"Mount profile report ABI");
static uintptr_t image;
static MountSnapshotProfileShared *shared;
static volatile LONG pending,phase,retired,inflight;
static volatile LONG64 generation;
static MountProfileSample *reading_sample;
/* Hook expands only in this diagnostic; production defaults to no observation. */
#define GPM_READ_OBSERVE(n) do { if(reading_sample) { ++reading_sample->reads;reading_sample->read_bytes+=(n); } } while(0)
#include "thumbnail_private_mount.h"
static uintptr_t q(uintptr_t at) { uintptr_t v=0;read_exact(GetCurrentProcess(),at,&v,8);return v; }
static DWORD owner(void) { DWORD n=0;read_exact(GetCurrentProcess(),image+0xA96EEAC,&n,4);return n; }
static BOOL context(void) { return GetCurrentThreadId()==owner() && ((unsigned char(*)(void))(image+0x3D3CFE0))() &&
 ((void *(*)(unsigned))(image+0x3C60150))(1)==((void *(*)(void))(image+0x3D354D0))(); }
static BOOL guards(void) {
 image=(uintptr_t)GetModuleHandleW(L"forzahorizon6.exe");WCHAR path[2048];BYTE digest[32],bytes[16];
 if(!image || !known_header(GetCurrentProcess(),image) || !GetModuleFileNameW((HMODULE)image,path,2048) || !hash_file(path,digest) || memcmp(digest,expected_digest,32))return FALSE;
 static const struct { uintptr_t rva;unsigned char bytes[16]; } contracts[]={
 {0x38D2730,{0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x10,0x49,0x89,0x4b,0x8,0x57,0x48,0x83,0xec,0x60}},
 {0x3D3CFE0,{0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x55,0x8c,0xce,0x6,0xe8,0x0,0xe3,0xd2,0xfc}},
 {0x3C60150,{0x8b,0x15,0xea,0x5c,0xf7,0x6,0x65,0x48,0x8b,0x4,0x25,0x58,0x0,0x0,0x0,0x48}},
 {0x3D354D0,{0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x65,0x7,0xcf,0x6,0xe8,0x10,0x5e,0xd3,0xfc}}
 };
 for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++)if(!read_exact(GetCurrentProcess(),image+contracts[i].rva,bytes,16) || memcmp(bytes,contracts[i].bytes,16))return FALSE;
 return q(image+0x6B9B490+0x10)==image+0x5AE170 && q(image+0x6B9B490+0x18)==image+0x5A8600;
}
static void sample(const ThumbnailPrivateMount *state,int fast,MountProfileSample *out) {
 LARGE_INTEGER begin,end;GpmSnapshot snapshot;memset(&snapshot,0,sizeof(snapshot));
 reading_sample=out;QueryPerformanceCounter(&begin);
 out->success=fast ? gpm_snapshot_fast(state,&snapshot):gpm_snapshot_full(state,&snapshot);
 QueryPerformanceCounter(&end);reading_sample=NULL;
 out->ticks=(uint64_t)(end.QuadPart-begin.QuadPart);out->milliseconds=(double)out->ticks*1000.0/(double)shared->frequency;
 out->count=snapshot.count;out->own=snapshot.own;out->prefix_count=snapshot.prefix_count;out->sum=snapshot.sum;out->xor_value=snapshot.xor_value;
}
static void action(void) {
 if(!context()) { shared->error=2;return; }
 ++shared->callback_count;shared->owner_thread=owner();shared->invoke_thread=GetCurrentThreadId();
 if(retired || phase!=1 || shared->callback_count!=1) { shared->error=3;return; }
 LARGE_INTEGER begin,end,frequency;QueryPerformanceCounter(&begin);QueryPerformanceFrequency(&frequency);
 if(frequency.QuadPart<=0) { shared->error=4;return; }shared->frequency=(uint64_t)frequency.QuadPart;
 ThumbnailPrivateMount state={0};state.image=image;state.manager=q(image+0xA8AEF68);state.filesystem=0;shared->manager=state.manager;
 if(!state.manager || q(state.manager)!=image+0x6B9B490 || !gpm_guard(image)) { shared->error=5;return; }
 shared->manager_refs_before=gpm_u(state.manager+0x20);
 if(!shared->manager_refs_before || shared->manager_refs_before>1000000) { shared->error=6;return; }
 shared->manager_refs_pinned=gpm_ref(image,state.manager,1);
 sample(&state,0,&shared->full);sample(&state,1,&shared->fast);
 shared->comparable=shared->full.success && shared->fast.success && shared->full.count==shared->fast.count && shared->full.prefix_count==shared->fast.prefix_count && !shared->full.own && !shared->fast.own;
 shared->manager_refs_before_release=gpm_u(state.manager+0x20);shared->manager_refs_after=gpm_ref(image,state.manager,0);shared->manager_released=1;
 QueryPerformanceCounter(&end);shared->callback_ticks=(uint64_t)(end.QuadPart-begin.QuadPart);
 if(!shared->comparable)shared->error=7;
 shared->status=2;
}
typedef struct Work { const void *vtable;LONG64 generation; } Work;
typedef struct QueuedWork { Work inline_work;unsigned char storage[0x28];Work *work; } QueuedWork;
_Static_assert(offsetof(QueuedWork,work)==0x38,"Native work layout");
static Work *clone(Work *,void *);
static void noop(Work *w) { (void)w; }
static void invoke(Work *w) {
 if(w->generation!=InterlockedCompareExchange64(&generation,0,0) || InterlockedCompareExchange(&pending,2,1)!=1)return;
 InterlockedIncrement(&inflight);InterlockedIncrement((volatile LONG *)&shared->inflight);action();
 /* A timed-out worker cannot cancel a native call already executing. If it
  * returns late, clean only our own objects on this same owner callback. */

 InterlockedDecrement(&inflight);InterlockedDecrement((volatile LONG *)&shared->inflight);MemoryBarrier();InterlockedExchange(&pending,0);shared->pending_job=0;
}
static const void *type(Work *w) { (void)w;return &type; }
static void destroy(Work *w,unsigned char free_memory) { if(free_memory)HeapFree(GetProcessHeap(),0,w); }
static const struct { Work *(*clone)(Work *,void *);void(*noop)(Work *);void(*invoke)(Work *);const void *(*type)(Work *);void(*destroy)(Work *,unsigned char); }
 table={clone,noop,invoke,type,destroy};
static Work *clone(Work *w,void *buffer) { (void)buffer;Work *c=HeapAlloc(GetProcessHeap(),0,sizeof(*c));if(c) { c->vtable=&table;c->generation=w->generation; }return c; }
static BOOL queue(LONG next) {
 phase=next;LONG64 n=InterlockedIncrement64(&generation);InterlockedExchange(&pending,1);shared->pending_job=1;
 QueuedWork f={.inline_work={&table,n}};f.work=&f.inline_work;
 ((void(*)(void *,unsigned char))(image+0x38D2730))(&f,0);
 ULONGLONG start=GetTickCount64();while(pending && GetTickCount64()-start<10000)Sleep(10);
 return !pending;
}
static DWORD WINAPI worker(void *ignored) {
 (void)ignored;WCHAR name[96];swprintf(name,96,L"Local\\FH6MountSnapshotProfileProbeV1-%lu",GetCurrentProcessId());
 HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
 shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
 if(!shared || shared->magic!=MOUNT_PROFILE_MAGIC || shared->bytes!=sizeof(*shared))return 1;
 shared->started_ms=GetTickCount64();
 if(!guards()) { shared->error=1;shared->status=4;return 1; }
 if(!queue(1)) { InterlockedExchange(&retired,1);shared->error=13;shared->status=4;return 1; }
 InterlockedExchange(&retired,1);

 if(shared->status!=2 && !shared->error)shared->error=14;
 shared->finished_ms=GetTickCount64();MemoryBarrier();shared->status=shared->manager_released && shared->callback_count==1 && !inflight ? 3:4;
 /* Queued function code and mapped report remain resident. */
 return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
 (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }return TRUE;
}
