/* Standalone native catalogue source/row lifecycle; no page or code modification. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include "native/process_support.h"
#include "catalog_source_probe.h"
#include "accounts/account_bar_locator.h"
#include "catalog_source_probe_guards.h"
static uintptr_t image,source,row,page,provider;
static CatalogSourceProbeShared *shared;
static volatile LONG pending,phase,retired,inflight;
static volatile LONG64 generation;
static uintptr_t q(uintptr_t at) { uintptr_t v=0;read_exact(GetCurrentProcess(),at,&v,8);return v; }
static DWORD owner(void) { DWORD n=0;read_exact(GetCurrentProcess(),image+0xA96EEAC,&n,4);return n; }
static BOOL context(void) {
 return GetCurrentThreadId()==owner() && ((unsigned char(*)(void))(image+0x3D3CFE0))() &&
 ((void *(*)(unsigned))(image+0x3C60150))(1)==((void *(*)(void))(image+0x3D354D0))();
}
static uint64_t utc(void) { FILETIME t;GetSystemTimeAsFileTime(&t);return ((uint64_t)t.dwHighDateTime<<32)|t.dwLowDateTime; }
static void stage(uint32_t n) { shared->stage_ms=GetTickCount64();shared->stage_utc=utc();MemoryBarrier();shared->stage=n; }
static int word(void *unused,uintptr_t at,uint64_t *out) { (void)unused;return read_exact(GetCurrentProcess(),at,out,8); }
static BOOL pin_page(void) {
 AccountBarSearch *s=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*s));if(!s)return FALSE;
 s->base=image;s->garage=1;s->read=word;s->page_type=0x7043360;
 BOOL found=account_bar_locate(s);uintptr_t candidate=s->bar;HeapFree(GetProcessHeap(),0,s);
 if(!found || !candidate || q(candidate)!=image+0x7043360 || !*(unsigned char *)(candidate+0x3E1) ||
 q(image+0x7043360+0x570)!=image+0x4D94BA0 || q(image+0x7043360+0x5C0)!=image+0x4D6C910)return FALSE;
 uintptr_t p=(uintptr_t)((void *(*)(void *))(image+0x4D6C910))((void *)candidate);
 if(p!=candidate+0x4E0 || q(p)!=image+0x64D0F88 || !q(p+0x10))return FALSE;
 for(unsigned i=0;i<sizeof(catalog_provider_methods)/sizeof(*catalog_provider_methods);i++)
  if(q(image+0x64D0F88+i*8)!=image+catalog_provider_methods[i])return FALSE;
 unsigned char last=0;if(!read_exact(GetCurrentProcess(),q(p+0x10)+0x64F,&last,1))return FALSE;
 uint32_t refs=*(uint32_t *)(candidate+8);if(!refs || refs==UINT32_MAX)return FALSE;
 ++*(uint32_t *)(candidate+8);page=candidate;provider=p;
 shared->page=page;shared->page_vt=q(page)-image;shared->provider=provider;
 shared->provider_vt=q(provider)-image;shared->provider_data=q(provider+0x10);shared->page_pinned=1;return TRUE;
}
static BOOL guards(void) {
 image=(uintptr_t)GetModuleHandleW(L"forzahorizon6.exe");WCHAR path[2048];BYTE digest[32],bytes[256];
 if(!image || !known_header(GetCurrentProcess(),image) || !GetModuleFileNameW((HMODULE)image,path,2048) ||
 !hash_file(path,digest) || memcmp(digest,expected_digest,32))return FALSE;
 for(unsigned i=0;i<sizeof(catalog_guards)/sizeof(*catalog_guards);i++) {
  const struct CatalogGuard *g=catalog_guards+i;
  for(size_t at=0;at<g->bytes;at+=sizeof(bytes)) {
   size_t n=g->bytes-at;if(n>sizeof(bytes))n=sizeof(bytes);
   if(!read_exact(GetCurrentProcess(),image+g->rva+at,bytes,n) || memcmp(bytes,g->data+at,n))return FALSE;
  }
 }
 return q(image+0x6E4A060)==image+0x42A4B90 && q(image+0x6E4A0D8)==image+0x40F15F0 &&
 q(image+0x6E4A0F0)==image+0x42B1730 && q(image+0x6C94B80)==image+0xBB41F0;
}
static void release(uintptr_t p) {
 if(p && !--*(uint32_t *)(p+8))((void(*)(void *))(image+0x441840))((void *)p);
}
static void action(void) {
 if(!context()) { shared->error=2;return; }
 shared->owner_thread=owner();
 if(phase==1) {
  if(retired)return;
  stage(10);if(!pin_page()) { shared->error=15;return; }
  uintptr_t hub=q(image+0xA8AC0C8),db=hub ? q(hub+0x160):0;
  if(!hub || q(hub)!=image+0x6572530 || !db || q(db)!=image+0x6C944B0) { shared->error=3;return; }
  stage(20);void *type=((void *(*)(void))(image+0x42AA900))();
  void *memory=((void *(*)(size_t,void *))(image+0x3C4FA00))(0x170,type);
  if(!memory) { shared->error=4;return; }
  source=(uintptr_t)((void *(*)(void *))(image+0x42A33B0))(memory);
  shared->source=source;shared->source_vt=q(source)-image;shared->create_thread=GetCurrentThreadId();
  if(source!=(uintptr_t)memory || q(source)!=image+0x6E4A060 || !*(uint32_t *)(source+8) ||
   *(uint16_t *)(source+0x148)!=0) { shared->error=5;return; }
  /* RDX is a required native restriction receiver. The exact page getter
   * returns the retained page's embedded object, used by native selection too. */
  stage(30);shared->query_entered=1;shared->query_entered_ms=GetTickCount64();
  ((void(*)(void *,void *,const char *))(image+0x42B1730))((void *)source,(void *)provider,"Garage.Id=342");
  shared->query_returned_ms=GetTickCount64();shared->query_returned=1;stage(40);shared->status=1;
 } else if(phase==2) {
  stage(50);shared->poll_thread=GetCurrentThreadId();++shared->polls;
  if(!source || q(source)!=image+0x6E4A060) { shared->error=6;return; }
  /* Installed B8 data is the persistent loaded state. Native30B7C20
   * clears C8 after installation; pending-future readiness is not a gate. */
  uintptr_t data=q(source+0xB8);++shared->data_reads;
  shared->data=data;shared->data_vt=data ? q(data)-image:0;
  uintptr_t future=q(source+0xC8);shared->future=future;shared->predicate=q(source+0x100);
  shared->future_vt=future ? q(future)-image:0;shared->future_done=0;shared->future_result=0;
  shared->future_valid=future && q(future)==image+0x6C95EA8;shared->ready=0;
  if(shared->future_valid) {
   unsigned char done=0;if(read_exact(GetCurrentProcess(),future+0x10,&done,1))shared->future_done=done;
   shared->future_result=q(future+0x18);
   shared->ready=((unsigned char(*)(void *))(image+0x4123500))((void *)source);
  }
  if(!data)return;
  if(q(data)!=image+0x6C94A30) { shared->error=7;return; }
  shared->data_count=((uint32_t(*)(void *))(image+0xBB41F0))((void *)data);
  if(shared->data_count!=1) { shared->error=8;return; }
  void *out=NULL;void **result=((void **(*)(void *,void **,void *,uint32_t))(image+0x40F15F0))((void *)source,&out,(void *)source,0);
  row=(uintptr_t)out;stage(60);shared->row=row;shared->row_vt=q(row)-image;
  if(result!=&out || !row || q(row)!=image+0x6E25248) { shared->error=9;return; }
  shared->source_pin_valid=q(row+0x60)==source && *(uint32_t *)(row+0x68)==0;
  shared->model=((uint32_t(*)(void *,const char *))(image+0x30B3B70))((void *)row,"ModelId");
  shared->id=((uint32_t(*)(void *,const char *))(image+0x30B3B70))((void *)row,"Id");
  if(!shared->source_pin_valid || shared->model!=342 || shared->id!=342)shared->error=10;
  shared->status=2;
 } else {
  stage(70);shared->cleanup_thread=GetCurrentThreadId();
  if(row) { if(q(row)!=image+0x6E25248) { shared->error=11;return; }release(row);row=0;shared->row_released=1; }
  if(source) { if(q(source)!=image+0x6E4A060) { shared->error=12;return; }release(source);source=0;shared->source_released=1; }
  if(page) { if(q(page)!=image+0x7043360) { shared->error=16;return; }release(page);page=provider=0;shared->page_released=1; }stage(80);
 }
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
 if(retired && phase!=3) { phase=3;action();shared->finished_ms=GetTickCount64(); }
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
 (void)ignored;WCHAR name[96];swprintf(name,96,L"Local\\FH6CatalogSourceProbeV3-%lu",GetCurrentProcessId());
 HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
 shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
 if(!shared || shared->magic!=CATALOG_PROBE_MAGIC || shared->bytes!=sizeof(*shared))return 1;
 shared->started_ms=GetTickCount64();
 if(!guards()) { shared->error=1;shared->status=4;return 1; }
 if(!queue(1)) { InterlockedExchange(&retired,1);shared->error=13;shared->status=4;return 1; }
 ULONGLONG start=GetTickCount64();
 while(!shared->error && shared->status!=2 && GetTickCount64()-start<CATALOG_PROBE_SECONDS*1000ULL && shared->heartbeat && GetTickCount64()-shared->heartbeat<3000) {
  if(!queue(2)) { shared->error=13;break; }Sleep(50);
 }
 InterlockedExchange(&retired,1);
 if(!pending && !queue(3) && !shared->error)shared->error=13;
 if(shared->status!=2 && !shared->error)shared->error=14;
 shared->finished_ms=GetTickCount64();MemoryBarrier();shared->status=shared->row_released && shared->source_released && shared->page_released && !inflight ? 3:4;
 /* Queued function code and mapped report remain resident. */
 return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
 (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }return TRUE;
}
