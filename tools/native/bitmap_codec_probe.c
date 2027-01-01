/* Standalone native BitmapImageSource URI loading; never binds or changes UI. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include <math.h>
#include "native/process_support.h"
#include "bitmap_codec_probe.h"
#include "accounts/garage_filter_shared.h"
_Static_assert(sizeof(BitmapAssetProbeShared)==6680,"Bitmap codec V1 diagnostic report ABI");

static uintptr_t image,bitmap[4];
static BitmapAssetProbeShared *shared;
static volatile LONG pending,phase,retired,inflight;
static volatile LONG64 generation;
static HANDLE source_mapping,source_mutex;
static const GarageFilterShared *source_view;
static GarageFilterShared *source_snapshot;
/* Borrow only an ALREADY active private mount. This probe never registers or
 * retains a mount and must stop submitting/polling when its owner retires. */
static int borrow_mount(void) {
 if(!source_view || !source_mutex || !source_snapshot)return -1;
 DWORD locked=WaitForSingleObject(source_mutex,0);
 if(locked!=WAIT_OBJECT_0 && locked!=WAIT_ABANDONED)return 0;
 memcpy(source_snapshot,source_view,sizeof(*source_snapshot));ReleaseMutex(source_mutex);
 ++shared->mount_checks;
 shared->source_status=source_snapshot->status;shared->source_ready=source_snapshot->thumbnail_source_ready;
 shared->mount_active=source_snapshot->thumbnail_mount_active;shared->mount_refs=source_snapshot->thumbnail_mount_refs;
 ULONGLONG now=GetTickCount64();
 int current=source_snapshot->magic==GARAGE_FILTER_MAGIC && source_snapshot->bytes==sizeof(*source_snapshot) &&
  source_snapshot->enabled && source_snapshot->heartbeat && now>=source_snapshot->heartbeat &&
  now-source_snapshot->heartbeat<=GARAGE_FILTER_TTL && source_snapshot->status==GARAGE_FILTER_APPLIED &&
  source_snapshot->thumbnail_source_ready && source_snapshot->thumbnail_mount_active && source_snapshot->thumbnail_mount_refs &&
  !source_snapshot->thumbnail_retiring && !source_snapshot->thumbnail_error;
 if(!current)shared->mount_lost=1;return current ? 1:-1;
}
static uintptr_t q(uintptr_t at) { uintptr_t v=0;read_exact(GetCurrentProcess(),at,&v,8);return v; }
static DWORD owner(void) { DWORD n=0;read_exact(GetCurrentProcess(),image+0xA96EEAC,&n,4);return n; }
static BOOL context(void) { return GetCurrentThreadId()==owner() && ((unsigned char(*)(void))(image+0x3D3CFE0))() &&
 ((void *(*)(unsigned))(image+0x3C60150))(1)==((void *(*)(void))(image+0x3D354D0))(); }
static uint64_t utc(void) { FILETIME t;GetSystemTimeAsFileTime(&t);return ((uint64_t)t.dwHighDateTime<<32)|t.dwLowDateTime; }
static void stage(uint32_t n) { shared->stage_ms=GetTickCount64();shared->stage_utc=utc();shared->stage=n; }
static BOOL guards(void) {
 image=(uintptr_t)GetModuleHandleW(L"forzahorizon6.exe");WCHAR path[2048];BYTE digest[32],bytes[16];
 if(!image || !known_header(GetCurrentProcess(),image) || !GetModuleFileNameW((HMODULE)image,path,2048) || !hash_file(path,digest) || memcmp(digest,expected_digest,32))return FALSE;
 static const struct { uintptr_t rva;unsigned char bytes[16]; } contracts[]={
  {0x38D2730,{0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x10,0x49,0x89,0x4b,0x8,0x57,0x48,0x83,0xec,0x60}},
  {0x3D3CFE0,{0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x55,0x8c,0xce,0x6,0xe8,0x0,0xe3,0xd2,0xfc}},
  {0x3C60150,{0x8b,0x15,0xea,0x5c,0xf7,0x6,0x65,0x48,0x8b,0x4,0x25,0x58,0x0,0x0,0x0,0x48}},
  {0x3D354D0,{0x48,0x83,0xec,0x28,0x48,0x8b,0xd,0x65,0x7,0xcf,0x6,0xe8,0x10,0x5e,0xd3,0xfc}},
  {0x3B47950,{0xe9,0xdb,0x82,0xfe,0xff,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
  {0x3BDCF20,{0xe9,0xb,0xeb,0xfe,0xff,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
  {0x3C4FA00,{0x48,0x89,0x5c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0xe8,0xbe,0x32}},
  {0x3F70190,{0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}},
  {0x3CC7810,{0x40,0x53,0x48,0x83,0xec,0x30,0x41,0xb8,0xff,0xff,0xff,0xff,0x48,0x8b,0xd9,0xe8}},
  {0x3BCDDE0,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x4c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x48}},
  {0x3F71AE0,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x8,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56}},
  {0x3F73D80,{0x48,0x83,0xec,0x58,0xf,0x29,0x74,0x24,0x40,0x48,0x8b,0x51,0x28,0x48,0x85,0xd2}},
  {0x3F73F00,{0x48,0x83,0xec,0x58,0xf,0x29,0x74,0x24,0x40,0x48,0x8b,0x51,0x28,0x48,0x85,0xd2}},
  {0x441840,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xf2,0x38,0x82,0x3,0x48,0x85}},
  {0x159E4B0,{0x48,0x83,0xb9,0x80,0x1,0x0,0x0,0x0,0xf,0x95,0xc0,0xc3,0xcc,0xcc,0xcc,0xcc}}
 };
 for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++)if(!read_exact(GetCurrentProcess(),image+contracts[i].rva,bytes,16) || memcmp(bytes,contracts[i].bytes,16))return FALSE;
 return q(image+0x6DFB288+0x40)==image+0x3F73D80 && q(image+0x6DFB288+0x48)==image+0x3F73F00 &&
  q(image+0x68939A0+0x98)==image+0x159E4B0;
}
static void release(uintptr_t p) { if(p && !--*(uint32_t *)(p+8))((void(*)(void *))(image+0x441840))((void *)p); }
static int string(uintptr_t value,char out[256]) {
 unsigned char raw[32];if(!read_exact(GetCurrentProcess(),value,raw,32))return 0;
 uint64_t length=0,capacity=0;memcpy(&length,raw+16,8);memcpy(&capacity,raw+24,8);
 if(length>=256 || length>capacity || capacity>1048576)return 0;
 uintptr_t chars=value;if(capacity>15)memcpy(&chars,raw,8);
 return read_exact(GetCurrentProcess(),chars,out,(SIZE_T)length+1) && !out[length];
}
static void action(void) {
 if(!context()) { shared->error=2;return; }shared->owner_thread=owner();
 if(phase==1) {
  if(retired || shared->created)return;
  int mounted=borrow_mount();if(!mounted)return;
  if(mounted<0) { shared->error=15;return; }
  for(unsigned i=0;i<4;i++) {
   stage(10+i);const char *path=shared->cases[i].uri;
   static const char stock[]="game:\\Media\\Stripped\\RC0\\Thumbnail_342_Big.png",private_prefix[]="game:\\media\\fh6mp_live\\";
   if((i==0 ? strcmp(path,stock):strncmp(path,private_prefix,sizeof(private_prefix)-1)) || strlen(path)>240) { shared->error=3;return; }
   void *kind=((void *(*)(void))(image+0x3B47950))();
   void *memory=((void *(*)(size_t,void *))(image+0x3C4FA00))(0xC8,kind);if(!memory) { shared->error=4;return; }
   bitmap[i]=(uintptr_t)((void *(*)(void *))(image+0x3F70190))(memory);
   if(bitmap[i]!=(uintptr_t)memory || q(bitmap[i])!=image+0x6DFB248 || q(bitmap[i]+0x30)!=image+0x6DFB288) { shared->error=5;return; }
   shared->created++;
   uintptr_t text=0;void **text_out=((void **(*)(void **,const char *))(image+0x3CC7810))((void **)&text,path);
   if(text_out!=(void **)&text || !text) { shared->error=6;return; }
   kind=((void *(*)(void))(image+0x3BDCF20))();memory=((void *(*)(size_t,void *))(image+0x3C4FA00))(0x48,kind);
   if(!memory) { release(text);shared->error=7;return; }
   uintptr_t uri=(uintptr_t)((void *(*)(void *,void *))(image+0x3BCDDE0))(memory,(void *)text);
   if(uri!=(uintptr_t)memory || q(uri)!=image+0x6D86338) { release(text);release(uri);shared->error=8;return; }
   ((void(*)(void *,void *,uint32_t))(image+0x3F71AE0))((void *)bitmap[i],(void *)uri,0x60000);
   release(uri);release(text);shared->cases[i].submitted=1;
  }
  shared->status=1;stage(20);
 } else if(phase==2) {
  int mounted=borrow_mount();if(!mounted)return;
  if(mounted<0) { shared->error=15;return; }
  ++shared->polls;unsigned ready=0;
  for(unsigned i=0;i<4;i++) {
   BitmapAssetCase *c=shared->cases+i;uintptr_t p=bitmap[i];
   if(!p || q(p)!=image+0x6DFB248) { shared->error=9;return; }
   read_exact(GetCurrentProcess(),p,c->bitmap_bytes,sizeof(c->bitmap_bytes));
   memcpy(&c->bitmap_ac,c->bitmap_bytes+0xAC,4);string(p+0x60,c->normalized);
   c->resource=q(p+0x58);if(!c->resource)continue;
   c->resource_vt=q(c->resource)-image;
   c->resource_read=read_exact(GetCurrentProcess(),c->resource,c->resource_bytes,sizeof(c->resource_bytes));
   if(c->resource_vt!=0x68939A0 || !c->resource_read) { shared->error=10;return; }
   c->state34=c->resource_bytes[0x34];if(c->state34<32)c->resource_states_seen|=1u<<c->state34;c->state35=c->resource_bytes[0x35];memcpy(&c->pending44,c->resource_bytes+0x44,4);
   string(c->resource+0x90,c->resolved);
   c->texture=q(c->resource+0x180);c->texture_read=c->texture && read_exact(GetCurrentProcess(),c->texture,c->texture_bytes,sizeof(c->texture_bytes));
   c->payload_bytes=q(c->texture+0x38);
   if(c->texture && q(c->texture)==image+0x6BC9360 && c->payload_bytes>=128)
    c->payload_header_read=read_exact(GetCurrentProcess(),q(c->texture+0x30),c->payload_header,128);
   if(c->payload_header_read && !c->ever_seen_payload) {
    c->ever_seen_payload=1;c->ever_payload_bytes=c->payload_bytes;memcpy(c->ever_payload_header,c->payload_header,128);
   }
   c->ready=c->state34==4 && c->state35==4 && c->pending44==0;
   if(c->ready) {
    c->height=((float(*)(void *))(image+0x3F73D80))((void *)(p+0x30));
    c->width=((float(*)(void *))(image+0x3F73F00))((void *)(p+0x30));
    c->ready=c->width>0 && c->width<32768 && c->height>0 && c->height<32768;
    ready+=c->ready;
   }
  }
  shared->ready_count=ready;
  if(shared->polls>=200 || ready==4)shared->status=2;
 } else {
  stage(30);shared->cleanup_thread=GetCurrentThreadId();
  for(unsigned i=0;i<4;i++)if(bitmap[i]) { release(bitmap[i]);bitmap[i]=0;++shared->released; }
  stage(40);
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
 (void)ignored;WCHAR name[96];swprintf(name,96,L"Local\\FH6BitmapCodecProbeV1-%lu",GetCurrentProcessId());
 HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
 shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
 if(!shared || shared->magic!=BITMAP_ASSET_MAGIC || shared->bytes!=sizeof(*shared))return 1;
 shared->started_ms=GetTickCount64();
 if(!guards()) { shared->error=1;shared->status=4;return 1; }
 WCHAR source_name[96],source_lock[96];garage_filter_names(GetCurrentProcessId(),source_name,source_lock);
 source_mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,source_name);
 source_mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,source_lock);
 source_view=source_mapping ? MapViewOfFile(source_mapping,FILE_MAP_READ,0,0,sizeof(*source_view)):NULL;
 source_snapshot=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*source_snapshot));
 if(!source_view || !source_mutex || !source_snapshot) { shared->error=15;shared->status=4;return 1; }
 ULONGLONG submit_start=GetTickCount64();
 while(!shared->created && !shared->error && GetTickCount64()-submit_start<3000) {
  if(!queue(1)) { InterlockedExchange(&retired,1);shared->error=13;shared->status=4;return 1; }Sleep(10);
 }
 if(!shared->created && !shared->error)shared->error=15;
 ULONGLONG start=GetTickCount64();
 while(!shared->error && shared->status!=2 && GetTickCount64()-start<BITMAP_ASSET_SECONDS*1000ULL && shared->heartbeat && GetTickCount64()-shared->heartbeat<3000) {
  if(!queue(2)) { shared->error=13;break; }Sleep(50);
 }
 InterlockedExchange(&retired,1);
 if(!pending && !queue(3) && !shared->error)shared->error=13;
 if(shared->status!=2 && !shared->error)shared->error=14;
 if(source_view)UnmapViewOfFile(source_view);source_view=NULL;
 if(source_mapping)CloseHandle(source_mapping);source_mapping=NULL;
 if(source_mutex)CloseHandle(source_mutex);source_mutex=NULL;
 if(source_snapshot)HeapFree(GetProcessHeap(),0,source_snapshot);source_snapshot=NULL;
 shared->finished_ms=GetTickCount64();MemoryBarrier();shared->status=shared->released==4 && !inflight ? 3:4;
 /* Queued function code and mapped report remain resident. */
 return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
 (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }return TRUE;
}
