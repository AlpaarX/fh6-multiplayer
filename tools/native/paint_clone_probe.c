/* One independent native ColourData clone on a retained Yellow F50 paint page. No purchase,
 * save, input, code/vtable patch, or fabricated receipt. DLL remains inert. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stddef.h>
#include "native/process_support.h"
#include "accounts/account_bar_locator.h"
#include "paint_clone_probe.h"
static uintptr_t image;
static PaintCloneProbeShared *shared;
static void *retained_page;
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
{0x4472f0, {0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x51,0x18,0x48,0x8b,0xd9,0x48,0x83,0xfa}},
{0x38d2730, {0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x10,0x49,0x89,0x4b,0x8,0x57,0x48,0x83,0xec,0x60}},
{0x3d3cfe0, {0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x55,0x8c,0xce,0x6,0xe8,0x0,0xe3,0xd2,0xfc}},
{0x3c60150, {0x8b,0x15,0xea,0x5c,0xf7,0x6,0x65,0x48,0x8b,0x4,0x25,0x58,0x0,0x0,0x0,0x48}},
{0x3d354d0, {0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x65,0x7,0xcf,0x6,0xe8,0x10,0x5e,0xd3,0xfc}},
{0x441840, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xf2,0x38,0x82,0x3,0x48,0x85}},
{0x4910fe0, {0x48,0x89,0x5c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x33,0xff,0x48,0x8b,0xd9,0x48}},
{0x89b850, {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x4c,0x24,0x8,0x57}},
{0x4913c90, {0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x54,0x24,0x10,0x55,0x56,0x57,0x41,0x54,0x41}},
{0x89eeb0, {0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x41}},
{0x4928660, {0x48,0x89,0x54,0x24,0x10,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x30,0x48}},
{0x4914ac0, {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}},
{0x4914d00, {0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x4c}},
{0x2bbe7e0, {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x4c,0x24,0x8,0x57}}
 };
 unsigned char b[16];for(unsigned i=0;i<sizeof(contracts)/sizeof(contracts[0]);i++)
 if(!read_exact(GetCurrentProcess(),image+contracts[i].rva,b,16) || memcmp(b,contracts[i].bytes,16))return 0;
 return 1;
}
static int word(void *unused,uintptr_t at,uint64_t *out) { (void)unused;return read_exact(GetCurrentProcess(),at,out,8); }
static void *locate(int *complete) {
 AccountBarSearch *s=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*s));if(!s) { *complete=0;return NULL; }
 s->base=image;s->garage=1;s->page_type=0x7031328;s->read=word;
 void *p=account_bar_locate(s) ? (void *)s->bar:NULL;*complete=!s->failed;HeapFree(GetProcessHeap(),0,s);return p;
}
static void release_page(void) {
 if(retained_page) { void *p=retained_page;retained_page=NULL;
  if(!--*(uint32_t *)((char *)p+8))((void(*)(void *))(image+0x441840))(p);
 }shared->released=1;
}
static uintptr_t q(uintptr_t p) { uintptr_t v=0;read_exact(GetCurrentProcess(),p,&v,8);return v; }
static uint32_t u(uintptr_t p) { uint32_t v=0;read_exact(GetCurrentProcess(),p,&v,4);return v; }
typedef struct { uintptr_t livery,map,begin,end,colour[32];uint64_t id[32];int32_t index[32];unsigned count; } PaintMap;
static int paint_map(uintptr_t resource,PaintMap *out) {
 memset(out,0,sizeof(*out));if(q(resource)!=image+0x6F91918 || u(resource+0x8C)!=342 || q(resource+0xD0)!=image+0x6F91E00)return 0;
 out->livery=q(resource+0x120);out->map=q(out->livery+0xA0);
 out->begin=q(out->map+0x10);out->end=q(out->map+0x18);
 if(!out->livery || !out->map || !out->begin || out->end<out->begin || (out->end-out->begin)%24)return 0;
 out->count=(unsigned)((out->end-out->begin)/24);if(out->count!=18)return 0;
 for(unsigned i=0;i<out->count;i++) {
  out->colour[i]=q(out->begin+24*i+8);out->id[i]=q(out->begin+24*i+16);out->index[i]=(int32_t)u(out->colour[i]+0x1C);
  if(!out->colour[i] || out->index[i]!=(i<7 ? 2:-1))return 0;
 }return 1;
}
static void destroy_colour(void *ref) {
 ((void(*)(void *))(image+0x4472F0))((char *)ref+0x10);
 uintptr_t resource=q((uintptr_t)ref+8);if(resource)((void(*)(void *))q(q(resource)+0x18))((void *)resource);
}
static void action(void) {
 if(!native_context()) { shared->error=2;return; }
 shared->owner_thread=GetCurrentThreadId();shared->invoke_thread=GetCurrentThreadId();
 if(phase!=1) { release_page();return; }
 if(retired)return;int complete=0;void *page=locate(&complete);
 if(!complete || !page || (uintptr_t)page!=shared->expected_page || q((uintptr_t)page)!=image+0x7031328 ||
 !*((unsigned char *)page+0x3E1) || u((uintptr_t)page+0x50C)!=342 || u((uintptr_t)page+0x598)!=2 || u((uintptr_t)page+0x51C)!=2) { shared->error=3;return; }
 uint32_t refs=*(uint32_t *)((char *)page+8);if(!refs || refs==UINT32_MAX) { shared->error=4;return; }
 ++*(uint32_t *)((char *)page+8);retained_page=page;
 shared->page=(uintptr_t)page;shared->model=342;shared->before_active=1;
 uintptr_t source=(uintptr_t)page+0x528,resource=q(source+8);PaintMap before,after,copy={0};
 unsigned char snapshot[0x50];if(!read_exact(GetCurrentProcess(),source,snapshot,sizeof(snapshot)) || u(resource+0x88)!=1 || !paint_map(resource,&before)) { shared->error=5;return; }
 shared->source_refs_before=u(resource+8);
 _Alignas(16) unsigned char clone_ref[0x50],temp[0x50];
 ((void *(*)(void *))(image+0x4910FE0))(clone_ref);
 ((void *(*)(void *,const void *))(image+0x89B850))(temp,(void *)source);
 ((void(*)(void *,void *,int))(image+0x4913C90))(clone_ref,temp,4);
 shared->requested=1;uintptr_t cloned=q((uintptr_t)clone_ref+8);
 if(!cloned || cloned==resource || u(cloned+0x88)!=4 || !paint_map(cloned,&copy) || copy.livery==before.livery || copy.map==before.map || copy.begin==before.begin)shared->error=6;
 if(!shared->error)for(unsigned i=0;i<18;i++) {
  if(copy.id[i]!=before.id[i])shared->error=6;
  for(unsigned j=0;j<18;j++)if(copy.colour[i]==before.colour[j])shared->error=6;
 }
 shared->independent=!shared->error;shared->colours=copy.count;
 if(!shared->error) {
  uintptr_t stream=q(cloned+0xA8),buffer=q(stream+0x30);uint64_t size=q(stream+0x38);
  if(q(stream)!=image+0x6BC9360 || !buffer || size<24 || size>PAINT_CLONE_MAX_BYTES ||
     !read_exact(GetCurrentProcess(),buffer,shared->payload,(SIZE_T)size) ||
     *(uint32_t *)shared->payload!=0x63726C76 || *(uint32_t *)(shared->payload+4)!=2 || *(uint32_t *)(shared->payload+16)!=342)shared->error=7;
  else shared->payload_bytes=(uint32_t)size;
 }
 destroy_colour(clone_ref);
 shared->source_refs_after=u(resource+8);unsigned char final[0x50];
 shared->source_unchanged=read_exact(GetCurrentProcess(),source,final,sizeof(final)) && !memcmp(snapshot,final,sizeof(final)) &&
 paint_map(resource,&after) && !memcmp(&before,&after,sizeof(before)) && shared->source_refs_before==shared->source_refs_after;
 if(!shared->source_unchanged && !shared->error)shared->error=8;
 shared->after_active=*((unsigned char *)page+0x3E1);if(!shared->after_active && !shared->error)shared->error=9;
 release_page();shared->detached=1;shared->status=1;
}
typedef struct Work { const void *vtable;LONG64 generation; } Work;
typedef struct { Work inline_work;unsigned char storage[0x28];Work *work; } QueuedWork;
_Static_assert(offsetof(QueuedWork,work)==0x38,"Native owner job ABI");
static Work *clone(Work *,void *);static void noop(Work *w) { (void)w; }
static void invoke(Work *w) {
 if(w->generation!=InterlockedCompareExchange64(&generation,0,0) || InterlockedCompareExchange(&pending,2,1)!=1)return;
 InterlockedIncrement((volatile LONG *)&shared->inflight);action();
 if(retired && retained_page)release_page();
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
 (void)unused;WCHAR name[96];swprintf(name,96,L"Local\\FH6PaintCloneProbeV1-%lu",GetCurrentProcessId());
 HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
 if(!shared || shared->magic!=PAINT_CLONE_PROBE_MAGIC || shared->bytes!=sizeof(*shared))return 1;
 image=(uintptr_t)GetModuleHandleW(L"forzahorizon6.exe");WCHAR path[2048];BYTE digest[32];shared->started_ms=GetTickCount64();
 if(!image || !known_header(GetCurrentProcess(),image) || !GetModuleFileNameW((HMODULE)image,path,2048) ||
 !hash_file(path,digest) || memcmp(digest,expected_digest,32) || !probe_guard()) { shared->error=1;shared->status=4;return 1; }
 if(!queue(1)) { retired=1;shared->error=6;shared->status=4;return 1; }
 InterlockedExchange(&retired,1);if(!pending && !queue(3) && !shared->error)shared->error=6;
 shared->finished_ms=GetTickCount64();MemoryBarrier();shared->status=shared->requested && shared->detached && shared->released && !shared->inflight && !pending && !shared->error ? 3:4;
 return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
 (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }return TRUE;
}
