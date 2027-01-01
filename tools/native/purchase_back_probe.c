/* One normal Back event on one retained native F50 paint page. No purchase,
 * save, input, code/vtable patch, or fabricated receipt. DLL remains inert. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stddef.h>
#include "native/process_support.h"
#include "accounts/account_bar_locator.h"
#include "purchase_back_probe.h"
static uintptr_t image;
static PurchaseBackProbeShared *shared;
static void *retained_page;
static volatile LONG pending,retired,phase;
static volatile LONG64 generation;
static int native_context(void) {
 DWORD owner=0;if(!read_exact(GetCurrentProcess(),image+0xA96EEAC,&owner,4) || owner!=GetCurrentThreadId())return 0;
 return ((unsigned char(*)(void))(image+0x3D3CFE0))() &&
 ((void *(*)(unsigned))(image+0x3C60150))(1)==((void *(*)(void))(image+0x3D354D0))();
}
#include "accounts/purchase_back.h"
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
static void action(void) {
 if(!native_context()) { shared->error=2;return; }
 DWORD owner=0;read_exact(GetCurrentProcess(),image+0xA96EEAC,&owner,4);
 shared->owner_thread=owner;shared->invoke_thread=GetCurrentThreadId();
 if(phase==1) {
  if(retired)return;int complete=0;void *page=locate(&complete);
  if(!complete || !page || (uintptr_t)page!=shared->expected_page || *(uintptr_t *)page!=image+0x7031328 ||
     !*((unsigned char *)page+0x3E1) || *(uint32_t *)((char *)page+0x50C)!=342) { shared->error=3;return; }
  uint32_t refs=*(uint32_t *)((char *)page+8);if(!refs || refs==UINT32_MAX) { shared->error=4;return; }
  ++*(uint32_t *)((char *)page+8);retained_page=page;
  shared->page=(uintptr_t)page;shared->model=342;shared->before_active=1;
  shared->requested=purchase_back_request(page);shared->after_active=*((unsigned char *)page+0x3E1);
  if(!shared->requested)shared->error=5;shared->status=1;
 } else if(phase==2) {
  if(!retained_page)return;int complete=0;void *page=locate(&complete);
  shared->after_active=*((unsigned char *)retained_page+0x3E1);
  if(!shared->after_active && complete && page!=retained_page)shared->detached=1;
 } else release_page();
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
 (void)unused;WCHAR name[96];swprintf(name,96,L"Local\\FH6PurchaseBackProbeV1-%lu",GetCurrentProcessId());
 HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
 if(!shared || shared->magic!=PURCHASE_BACK_PROBE_MAGIC || shared->bytes!=sizeof(*shared))return 1;
 image=(uintptr_t)GetModuleHandleW(L"forzahorizon6.exe");WCHAR path[2048];BYTE digest[32];shared->started_ms=GetTickCount64();
 if(!image || !known_header(GetCurrentProcess(),image) || !GetModuleFileNameW((HMODULE)image,path,2048) ||
 !hash_file(path,digest) || memcmp(digest,expected_digest,32) || !purchase_back_guard()) { shared->error=1;shared->status=4;return 1; }
 if(!queue(1)) { retired=1;shared->error=6;shared->status=4;return 1; }
 ULONGLONG start=GetTickCount64();
 while(!shared->error && !shared->detached && GetTickCount64()-start<10000 && shared->heartbeat && GetTickCount64()-shared->heartbeat<3000) {
  if(!queue(2)) { shared->error=6;break; }Sleep(50);
 }
 InterlockedExchange(&retired,1);if(!pending && !queue(3) && !shared->error)shared->error=6;
 if(!shared->detached && !shared->error)shared->error=7;
 shared->finished_ms=GetTickCount64();MemoryBarrier();shared->status=shared->requested && shared->detached && shared->released && !shared->inflight && !pending && !shared->error ? 3:4;
 return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
 (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }return TRUE;
}
