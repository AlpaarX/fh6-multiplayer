/* Pure native URI normalization, no bitmap construction, I/O or UI binding. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include "native/process_support.h"
#include "uri_normalization_probe.h"
_Static_assert(sizeof(UriNormalizationShared)==7872,"URI normalization report ABI");
static uintptr_t image;
static UriNormalizationShared *shared;
static volatile LONG pending,phase,retired,inflight;
static volatile LONG64 generation;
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
 {0x3BDCF20,{0xe9,0xb,0xeb,0xfe,0xff,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
 {0x3C4FA00,{0x48,0x89,0x5c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0xe8,0xbe,0x32}},
 {0x3CC7810,{0x40,0x53,0x48,0x83,0xec,0x30,0x41,0xb8,0xff,0xff,0xff,0xff,0x48,0x8b,0xd9,0xe8}},
 {0x3BCDDE0,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x4c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x48}},
 {0x441840,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xf2,0x38,0x82,0x3,0x48,0x85}},
 {0x3F66930,{0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24}}
 };
 for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++)if(!read_exact(GetCurrentProcess(),image+contracts[i].rva,bytes,16) || memcmp(bytes,contracts[i].bytes,16))return FALSE;
 static const char base[]="GAME:\\Media\\UI";char actual[sizeof(base)];
 return read_exact(GetCurrentProcess(),image+0x6C27418,actual,sizeof(actual)) && !memcmp(base,actual,sizeof(base));
}
static void release(uintptr_t p) { if(p) { if(!--*(uint32_t *)(p+8))((void(*)(void *))(image+0x441840))((void *)p);++shared->released; } }
static int text(uintptr_t obj,char out[512]) {
 uintptr_t chars=q(obj+0x20);if(chars<0x10000 || chars>=UINT64_C(0x800000000000))return 0;
 for(unsigned i=0;i<512;i++) { if(!read_exact(GetCurrentProcess(),chars+i,out+i,1))return 0;if(!out[i])return 1; }return 0;
}
static void action(void) {
 if(!context()) { shared->error=2;return; }shared->owner_thread=owner();
 if(phase==1) {
  if(retired)return;
  for(unsigned i=0;i<URI_NORMALIZATION_CASES;i++) {
   stage(10+i);UriNormalizationCase *c=shared->cases+i;uintptr_t value=0,uri=0,normalized=0;
   if(!c->input[0] || strlen(c->input)>240) { shared->error=3;return; }
   ((void **(*)(void **,const char *))(image+0x3CC7810))((void **)&value,c->input);
   if(!value) { shared->error=4;return; }
   void *kind=((void *(*)(void))(image+0x3BDCF20))();
   void *memory=((void *(*)(size_t,void *))(image+0x3C4FA00))(0x48,kind);
   if(!memory) { release(value);shared->error=5;return; }
   uri=(uintptr_t)((void *(*)(void *,void *))(image+0x3BCDDE0))(memory,(void *)value);
   if(uri!=(uintptr_t)memory || q(uri)!=image+0x6D86338) { release(uri);release(value);shared->error=6;return; }
   ++shared->created;c->uri_vt=q(uri)-image;read_exact(GetCurrentProcess(),uri,c->uri_bytes,sizeof(c->uri_bytes));
   ((void **(*)(void **,const char *,void *))(image+0x3F66930))((void **)&normalized,(const char *)(image+0x6C27418),(void *)uri);
   if(normalized) { c->out_vt=q(normalized)-image;c->normalized_read=text(normalized,c->normalized); }
   if(c->normalized_read) {
    ++shared->normalized;c->virtual_temp=!strncmp(c->normalized,"temp:\\fh6mp_preview\\",20) || !strncmp(c->normalized,"temp:/fh6mp_preview/",20);
    shared->virtual_temp_cases+=c->virtual_temp;
   }
   release(normalized);release(uri);release(value);
   if(!c->normalized_read) { shared->error=7;return; }
  }
  shared->status=2;stage(30);
 } else { shared->cleanup_thread=GetCurrentThreadId();stage(40); }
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
 (void)ignored;WCHAR name[96];swprintf(name,96,L"Local\\FH6UriNormalizationProbeV1-%lu",GetCurrentProcessId());
 HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
 shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
 if(!shared || shared->magic!=URI_NORMALIZATION_MAGIC || shared->bytes!=sizeof(*shared))return 1;
 shared->started_ms=GetTickCount64();
 if(!guards()) { shared->error=1;shared->status=4;return 1; }
 if(!queue(1)) { InterlockedExchange(&retired,1);shared->error=13;shared->status=4;return 1; }
 InterlockedExchange(&retired,1);
 if(!pending && !queue(3) && !shared->error)shared->error=13;
 if(shared->status!=2 && !shared->error)shared->error=14;
 shared->finished_ms=GetTickCount64();MemoryBarrier();shared->status=shared->released==URI_NORMALIZATION_CASES*3 && !inflight ? 3:4;
 /* Queued function code and mapped report remain resident. */
 return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
 (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }return TRUE;
}
