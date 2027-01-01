/* Temporarily override one exact server-instance row image getter; restore after30 seconds. No native code bytes, ownership, input, or save writes. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stddef.h>
#include "native/process_support.h"
#include "thumbnail_binding_probe.h"
static uintptr_t image;
static ThumbnailBindingProbeShared *shared;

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
{0x38d2730, {0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x10,0x49,0x89,0x4b,0x8,0x57,0x48,0x83,0xec,0x60}},
{0x3d3cfe0, {0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x55,0x8c,0xce,0x6,0xe8,0x0,0xe3,0xd2,0xfc}},
{0x3c60150, {0x8b,0x15,0xea,0x5c,0xf7,0x6,0x65,0x48,0x8b,0x4,0x25,0x58,0x0,0x0,0x0,0x48}},
{0x3d354d0, {0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x65,0x7,0xcf,0x6,0xe8,0x10,0x5e,0xd3,0xfc}},
{0x4d8eeb0, {0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c}},
{0x441840, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xf2,0x38,0x82,0x3,0x48,0x85}},
{0x30b3b70, {0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57}}
 };
 unsigned char b[16];for(unsigned i=0;i<sizeof(contracts)/sizeof(contracts[0]);i++)
 if(!read_exact(GetCurrentProcess(),image+contracts[i].rva,b,16) || memcmp(b,contracts[i].bytes,16))return 0;
 return 1;
}
#include "accounts/garage_filter_shared.h"
#include "accounts/garage_filter_native_api.h"
static void observe_getter(void *row,const char *key,int wide,int overridden) {
 (void)row;if(!shared)return;
 InterlockedIncrement((volatile LONG *)(wide ? &shared->c0_calls:&shared->b8_calls));
 if(key && !strcmp(key,"BigThumbnail"))InterlockedIncrement((volatile LONG *)&shared->big_calls);
 if(key && !strcmp(key,"SmallThumbnail"))InterlockedIncrement((volatile LONG *)&shared->small_calls);
 if(overridden)InterlockedIncrement((volatile LONG *)&shared->overridden_calls);
}
#define GARAGE_THUMBNAIL_BIND_OBSERVE(row,key,wide,overridden) observe_getter(row,key,wide,overridden)
#include "accounts/garage_thumbnail_binding_native.h"
static HANDLE source_mutex;
static const GarageFilterShared *source_view;
static GarageFilterShared *snapshot;
static void *pinned_page,*pinned_row,*original_display;
static GarageEntry selected;
static uint32_t tag(const unsigned char id[16]) {
 uint32_t t=2166136261u;for(unsigned i=0;i<16;i++)t=(t^id[i])*16777619u;return t;
}
static int source_current(int initial) {
 if(WaitForSingleObject(source_mutex,0)!=WAIT_OBJECT_0)return 0;
 memcpy(snapshot,source_view,sizeof(*snapshot));ReleaseMutex(source_mutex);
 uint64_t now=GetTickCount64();
 if(snapshot->magic!=GARAGE_FILTER_MAGIC || snapshot->bytes!=sizeof(*snapshot) || !snapshot->enabled ||
 !snapshot->heartbeat || now<snapshot->heartbeat || now-snapshot->heartbeat>GARAGE_FILTER_TTL ||
 snapshot->status!=GARAGE_FILTER_APPLIED || snapshot->error || snapshot->selected_model!=342 ||
 snapshot->selected_generation!=snapshot->view.generation || snapshot->selected_revision!=snapshot->view.revision ||
 !auth_equal(snapshot->selected_session,snapshot->view.session,16) ||
 !garage_presentation_current(&snapshot->view,&snapshot->account,now))return -1;
 const GarageEntry *found=NULL;
 for(unsigned i=0;i<snapshot->view.count;i++)if(auth_equal(snapshot->view.cars[i].id,snapshot->selected_instance,16)) {
  if(found)return -1;found=&snapshot->view.cars[i];
 }
 if(!found || found->model!=342 || found->paint_kind!=1 || found->paint_index!=2 || tag(found->id)!=0x8517465d)return -1;
 if(initial) { selected=*found;shared->revision=snapshot->view.revision;shared->tag=tag(found->id); }
 else if(memcmp(&selected,found,sizeof(selected)) || shared->revision!=snapshot->view.revision)return -1;
 return 1;
}
static int cleanup(void) {
 if(!pinned_page) { shared->restored=shared->released=1;return 1; }
 if(!gti_restore(pinned_page))return 0;
 int active=*((unsigned char *)pinned_page+0x3E1);
 if(active && !gf_groups(pinned_page))return 0;
 int ok=*(uintptr_t *)pinned_row==image+0x6E25248 &&
  (!active || (*(void **)((char *)pinned_page+0x4C0)==pinned_row &&
  *(void **)((char *)pinned_page+0x4D0)==original_display));
 shared->restored=ok;gf_release(pinned_row);gf_release(pinned_page);pinned_row=pinned_page=NULL;
 shared->released=1;return ok;
}
static void action(void) {
 if(!native_context()) { shared->error=2;return; }
 gf_image=image;shared->owner_thread=GetCurrentThreadId();shared->invoke_thread=GetCurrentThreadId();(void)gf_api;
 if(phase==3) { if(!cleanup())shared->error=8;return; }
 if(retired)return;
 if(phase==1) {
  if(source_current(1)!=1) { shared->error=3;return; }
  void *page=NULL;if(!gf_lookup_page(&page) || !gf_page_valid(page)) { shared->error=4;return; }
  void *row=*(void **)((char *)page+0x4C0);uint32_t model=0;
  if(!gf_model(row,&model) || model!=342 || *(uintptr_t *)row!=image+0x6E25248) { shared->error=5;return; }
  gf_retain(page);gf_retain(row);pinned_page=page;pinned_row=row;original_display=*(void **)((char *)page+0x4D0);
  shared->page=(uintptr_t)page;shared->row=(uintptr_t)row;shared->model=model;
  if(!gti_bind(page,row,&selected,"game:\\media\\FH6MP_Preview\\f50-yellow-83e4096e.webp")) { shared->error=6;return; }
  shared->bound=1;
  if(!gf_groups(page) || *(void **)((char *)page+0x4C0)!=row || *(void **)((char *)page+0x4D0)!=original_display) { shared->error=7;return; }
  shared->selection_unchanged=1;shared->status=1;return;
 }
 if(phase==2) {
  if(source_current(0)<0 || !gf_page_valid(pinned_page) ||
   *(void **)((char *)pinned_page+0x4C0)!=pinned_row ||
   *(void **)((char *)pinned_page+0x4D0)!=original_display || !gti_row(pinned_row))shared->error=7;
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
 (void)unused;WCHAR name[96];swprintf(name,96,L"Local\\FH6ThumbnailBindingProbeV1-%lu",GetCurrentProcessId());
 HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
 if(!shared || shared->magic!=THUMBNAIL_BINDING_PROBE_MAGIC || shared->bytes!=sizeof(*shared))return 1;
 image=(uintptr_t)GetModuleHandleW(L"forzahorizon6.exe");gf_image=image;WCHAR path[2048];BYTE digest[32];shared->started_ms=GetTickCount64();
 if(!image || !known_header(GetCurrentProcess(),image) || !GetModuleFileNameW((HMODULE)image,path,2048) ||
 !hash_file(path,digest) || memcmp(digest,expected_digest,32) || !probe_guard() || !gti_guard()) { shared->error=1;shared->status=4;return 1; }
 WCHAR lock[96];garage_filter_names(GetCurrentProcessId(),name,lock);
 HANDLE source=OpenFileMappingW(FILE_MAP_READ,FALSE,name);source_mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,lock);
 source_view=source ? MapViewOfFile(source,FILE_MAP_READ,0,0,sizeof(*source_view)):NULL;
 snapshot=HeapAlloc(GetProcessHeap(),0,sizeof(*snapshot));
 if(!source_view || !source_mutex || !snapshot) { shared->error=9;shared->status=4;return 1; }
 if(!queue(1)) { retired=1;shared->error=10;shared->status=4;return 1; }
 ULONGLONG start=GetTickCount64();
 while(!shared->error && shared->bound && GetTickCount64()-start<30000 && shared->heartbeat && GetTickCount64()-shared->heartbeat<3000) {
  if(!queue(2)) { shared->error=10;break; }shared->held_ms=(uint32_t)(GetTickCount64()-start);Sleep(100);
 }
 InterlockedExchange(&retired,1);if(!pending && !queue(3) && !shared->error)shared->error=10;
 shared->finished_ms=GetTickCount64();MemoryBarrier();shared->status=shared->bound && shared->restored && shared->released &&
 shared->selection_unchanged && shared->held_ms>=29500 && shared->overridden_calls && !shared->inflight && !pending && !shared->error ? 3:4;
 return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
 (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }return TRUE;
}
