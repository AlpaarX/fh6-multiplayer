/* Rebuild Yellow F50 paint from only native model342 and factory index2. No live VM/page dependency. No purchase,
 * save, input, code/vtable patch, or fabricated receipt. DLL remains inert. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stddef.h>
#include "native/process_support.h"
#include "thumbnail_memory_probe.h"
static uintptr_t image;
static ThumbnailMemoryProbeShared *shared;

static volatile LONG pending,retired,phase;
static volatile LONG64 generation;
static int native_context(void) {
 DWORD owner=0;if(!read_exact(GetCurrentProcess(),image+0xA96EEAC,&owner,4) || owner!=GetCurrentThreadId())return 0;
 return ((unsigned char(*)(void))(image+0x3D3CFE0))() &&
 ((void *(*)(unsigned))(image+0x3C60150))(1)==((void *(*)(void))(image+0x3D354D0))();
}
static int probe_guard(void) {
 struct Contract { uintptr_t rva;unsigned char bytes[16]; };
 static const struct Contract contracts[]={
{0xbcc320, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xc7,0x1,0x1,0x0,0x0,0x0,0x48}},
{0x7eb190, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xda,0x48,0x8b,0xd1,0x48,0x8b,0xd,0x65}},
{0x4918610, {0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57}},
{0x4918610, {0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57}},
{0x38d2730, {0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x10,0x49,0x89,0x4b,0x8,0x57,0x48,0x83,0xec,0x60}},
{0x3d3cfe0, {0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x55,0x8c,0xce,0x6,0xe8,0x0,0xe3,0xd2,0xfc}},
{0x3c60150, {0x8b,0x15,0xea,0x5c,0xf7,0x6,0x65,0x48,0x8b,0x4,0x25,0x58,0x0,0x0,0x0,0x48}},
{0x3d354d0, {0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x65,0x7,0xcf,0x6,0xe8,0x10,0x5e,0xd3,0xfc}}
 };
 unsigned char b[16];for(unsigned i=0;i<sizeof(contracts)/sizeof(contracts[0]);i++)
 if(!read_exact(GetCurrentProcess(),image+contracts[i].rva,b,16) || memcmp(b,contracts[i].bytes,16))return 0;
 return 1;
}
static uintptr_t q(uintptr_t p) { uintptr_t v=0;read_exact(GetCurrentProcess(),p,&v,8);return v; }
static uint32_t u(uintptr_t p) { uint32_t v=0;read_exact(GetCurrentProcess(),p,&v,4);return v; }
static uintptr_t gf_image;
static int gdn_read(uintptr_t p,void *out,size_t n) { return read_exact(GetCurrentProcess(),p,out,n); }
static uintptr_t gdn_q(uintptr_t p) { return q(p); }
#define GARAGE_PAINT_RESOURCE_PRIORITY 1
#define GARAGE_PAINT_ADDRESS(rva) (image+(rva))
#include "accounts/garage_paint_native.h"
#include "garage_thumbnail_memory.h"
static GarageThumbnailMemory thumbnail;
static unsigned char *description;
static int colour_live;
static GaragePaintMap painted,after;
static unsigned char saved_ref[0x50];
static void cleanup(void) {
 if(thumbnail.started || thumbnail.resource)gtm_release(image,&thumbnail);
 if(colour_live) { gpn_destroy_colour(description+0x290);colour_live=0; }
 if(description) { HeapFree(GetProcessHeap(),0,description);description=NULL; }
 shared->released=1;
}
static int retained_yellow(void) {
 uintptr_t resource=(uintptr_t)thumbnail.resource;
 uintptr_t native_description=q(resource+0x80),retained=q(native_description+0xA0);
 GaragePaintMap copy;
 shared->render_priority=u(retained+0x88);
 if(!native_description || u(native_description+0x8C)!=342 || retained!=painted.resource ||
 !gpn_map(retained,342,&copy) || memcmp(&painted,&copy,sizeof(copy)))return 0;
 shared->render_yellow=1;return 1;
}
static void action(void) {
 if(!native_context()) { shared->error=2;return; }
 shared->owner_thread=GetCurrentThreadId();shared->invoke_thread=GetCurrentThreadId();gf_image=image;
 if(phase==3) { cleanup();return; }
 if(retired)return;
 if(phase==1) {
  description=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,0x6E0);if(!description) { shared->error=3;return; }
  *(uint32_t *)description=342;
  ((void(*)(void *))(image+0xBCC320))(description+8);
  uintptr_t hub=q(image+0xA8AC0C8),database=q(hub+0x160);
  if(!database || q(database)!=image+0x6C944B0 || q(q(database)+0x10)!=image+0x53FDB0) { shared->error=4;return; }
  ((void(*)(void *))q(q(database)+0x10))((void *)database);
  ((void(*)(void *,void *,uint32_t))(image+0x7EB190))(description+0xC,&database,342);
  ((void(*)(void *))(image+0x4910FE0))(description+0x290);colour_live=1;
  const uint64_t guid[2]={0,0};
  ((void(*)(void *,uint32_t,const void *,int,unsigned char))(image+0x4918610))(description+0x290,342,guid,0x7FFFFFFF,0);
  if(!gpn_apply(description,342,1,2) || !gpn_map(q((uintptr_t)description+0x298),342,&painted)) { shared->error=5;return; }
  shared->model=342;shared->colours=painted.count;shared->source_refs_before=u(painted.resource+0x30);
  memcpy(saved_ref,description+0x290,0x50);
  shared->requested=gtm_start(image,&thumbnail,description);shared->independent=1;
  if(!shared->requested) { shared->error=6;return; }
  if(!retained_yellow()) { shared->error=7;return; }
  shared->status=1;return;
 }
 if(phase==2) {
  uintptr_t job=q((uintptr_t)thumbnail.resource+0x268);
  shared->render_state=u(job+8);shared->memory_output=u(job+0x88);
  if(!retained_yellow()) { shared->error=7;return; }
  size_t bytes=0;int result=gtm_copy_image(image,&thumbnail,shared->payload,sizeof(shared->payload),&bytes);
  if(result<0) { shared->error=8;return; }if(!result)return;
  shared->payload_bytes=(uint32_t)bytes;
  shared->source_unchanged=!memcmp(saved_ref,description+0x290,0x50) &&
   gpn_map(painted.resource,342,&after) && !memcmp(&painted,&after,sizeof(after));
  if(!shared->source_unchanged) { shared->error=9;return; }
  shared->source_refs_after=u(painted.resource+0x30);cleanup();shared->detached=1;
 }
}
typedef struct Work { const void *vtable;LONG64 generation; } Work;
typedef struct { Work inline_work;unsigned char storage[0x28];Work *work; } QueuedWork;
_Static_assert(offsetof(QueuedWork,work)==0x38,"Native owner job ABI");
static Work *clone(Work *,void *);static void noop(Work *w) { (void)w; }
static void invoke(Work *w) {
 if(w->generation!=InterlockedCompareExchange64(&generation,0,0) || InterlockedCompareExchange(&pending,2,1)!=1)return;
 InterlockedIncrement((volatile LONG *)&shared->inflight);action();

 InterlockedDecrement((volatile LONG *)&shared->inflight);MemoryBarrier();InterlockedExchange(&pending,0);shared->pending=0;
}
static const void *type(Work *w) { (void)w;return &type; }
static void destroy(Work *w,unsigned char free_memory) { if(free_memory)HeapFree(GetProcessHeap(),0,w); }
static const struct { Work *(*clone)(Work *,void *);void(*empty)(Work *);void(*invoke)(Work *);const void *(*type)(Work *);void(*destroy)(Work *,unsigned char); }
 table={clone,noop,invoke,type,destroy};
static Work *clone(Work *w,void *unused) { (void)unused;Work *c=HeapAlloc(GetProcessHeap(),0,sizeof(*c));if(c) { c->vtable=&table;c->generation=w->generation; }return c; }
static int queue(LONG next) {
 phase=next;LONG64 n=InterlockedIncrement64(&generation);InterlockedExchange(&pending,1);shared->pending=1;
 QueuedWork f={.inline_work={&table,n}};f.work=&f.inline_work;((void(*)(void *,unsigned char))(image+0x38D2730))(&f,0);
 ULONGLONG start=GetTickCount64();while(pending && GetTickCount64()-start<5000)Sleep(10);return !pending;
}
static DWORD WINAPI worker(void *unused) {
 (void)unused;WCHAR name[96];swprintf(name,96,L"Local\\FH6ThumbnailMemoryProbeV1-%lu",GetCurrentProcessId());
 HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
 if(!shared || shared->magic!=THUMBNAIL_MEMORY_PROBE_MAGIC || shared->bytes!=sizeof(*shared))return 1;
 image=(uintptr_t)GetModuleHandleW(L"forzahorizon6.exe");gf_image=image;WCHAR path[2048];BYTE digest[32];shared->started_ms=GetTickCount64();
 if(!image || !known_header(GetCurrentProcess(),image) || !GetModuleFileNameW((HMODULE)image,path,2048) ||
 !hash_file(path,digest) || memcmp(digest,expected_digest,32) || !probe_guard() || !gtm_guard(image) || !gpn_guard()) { shared->error=1;shared->status=4;return 1; }
 if(!queue(1)) { retired=1;shared->error=10;shared->status=4;return 1; }
 ULONGLONG start=GetTickCount64();
 while(!shared->error && !shared->detached && GetTickCount64()-start<30000 && shared->heartbeat && GetTickCount64()-shared->heartbeat<3000) {
  if(!queue(2)) { shared->error=10;break; }Sleep(50);
 }
 InterlockedExchange(&retired,1);if(!pending && !queue(3) && !shared->error)shared->error=10;
 if(!shared->detached && !shared->error)shared->error=11;
 shared->finished_ms=GetTickCount64();MemoryBarrier();shared->status=shared->requested && shared->detached && shared->released &&
 shared->source_unchanged && shared->render_yellow && shared->payload_bytes && !shared->inflight && !pending && !shared->error ? 3:4;
 return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
 (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }return TRUE;
}
