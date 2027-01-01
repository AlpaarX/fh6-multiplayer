/* Rebuild Yellow F50 paint from only native model342 and factory index2. No live VM/page dependency. No purchase,
 * save, input, code/vtable patch, or fabricated receipt. DLL remains inert. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stddef.h>
#include "native/process_support.h"
#include "paint_palette_probe.h"
static uintptr_t image;
static PaintPaletteProbeShared *shared;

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
{0x49259a0, {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}},
{0x299cdf0, {0x48,0x8b,0xc4,0x48,0x89,0x58,0x8,0x48,0x89,0x68,0x10,0x48,0x89,0x70,0x20,0x57}},
{0x49ce5e0, {0x48,0x89,0x54,0x24,0x10,0x48,0x89,0x4c,0x24,0x8,0x55,0x53,0x56,0x57,0x41,0x54}},
{0x9d6ca0, {0x40,0x57,0x41,0x56,0x48,0x83,0xec,0x38,0x48,0x8b,0x39,0x4c,0x8b,0xf1,0x48,0x85}},
{0x4189f0, {0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x51,0x18,0x48,0x8b,0xd9,0x48,0x83,0xfa}},
{0x4918610, {0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57}},
{0x49366d0, {0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x10,0x49,0x89,0x6b,0x18,0x49,0x89,0x73,0x20,0x57}},
{0x2a46a90, {0xb8,0x1,0x0,0x0,0x0,0xf0,0xf,0xc1,0x41,0x30,0xff,0xc0,0xc3,0xcc,0xcc,0xcc}},
{0x33219c0, {0x48,0x89,0x5c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xbb,0xff,0xff}},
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
static uintptr_t q(uintptr_t p) { uintptr_t v=0;read_exact(GetCurrentProcess(),p,&v,8);return v; }
static uint32_t u(uintptr_t p) { uint32_t v=0;read_exact(GetCurrentProcess(),p,&v,4);return v; }
typedef struct { uintptr_t livery,map,begin,end,colour[32];uint64_t id[32];int32_t index[32];unsigned count; } PaintMap;
static int paint_map(uintptr_t resource,PaintMap *out,int expected) {
 memset(out,0,sizeof(*out));if(q(resource)!=image+0x6F91918 || u(resource+0x8C)!=342 || q(resource+0xD0)!=image+0x6F91E00)return 0;
 out->livery=q(resource+0x120);out->map=q(out->livery+0xA0);
 out->begin=q(out->map+0x10);out->end=q(out->map+0x18);
 if(!out->livery || !out->map || !out->begin || out->end<out->begin || (out->end-out->begin)%24)return 0;
 out->count=(unsigned)((out->end-out->begin)/24);if(out->count!=18)return 0;
 for(unsigned i=0;i<out->count;i++) {
  out->colour[i]=q(out->begin+24*i+8);out->id[i]=q(out->begin+24*i+16);out->index[i]=(int32_t)u(out->colour[i]+0x1C);
  if(!out->colour[i] || q(out->colour[i])!=image+0x6F91E18 || (expected!=-2 && out->index[i]!=(i<7 ? expected:-1)))return 0;
 }return 1;
}
static void destroy_colour(void *ref) {
 ((void(*)(void *))(image+0x4472F0))((char *)ref+0x10);
 uintptr_t resource=q((uintptr_t)ref+8);if(resource)((void(*)(void *))q(q(resource)+0x18))((void *)resource);
}
static void clone_colour(void *dest,const void *source,int priority) {
 _Alignas(16) unsigned char temp[0x50];
 ((void *(*)(void *))(image+0x4910FE0))(dest);
 ((void *(*)(void *,const void *))(image+0x89B850))(temp,source);
 ((void(*)(void *,void *,int))(image+0x4913C90))(dest,temp,priority);
}
static void action(void) {
 if(!native_context()) { shared->error=2;return; }
 shared->owner_thread=GetCurrentThreadId();shared->invoke_thread=GetCurrentThreadId();
 if(phase!=1 || retired)return;
 shared->model=342;
 _Alignas(16) unsigned char path[0x20]={0},stock[0x50],work[0x50],final[0x50];
 uintptr_t palette[3]={0};int path_live=0,palette_live=0,stock_live=0,work_live=0,final_live=0;
 PaintMap original={0},painted={0},exported={0},after={0};
 ((void *(*)(void *,unsigned))(image+0x299CDF0))(path,342);path_live=1;
 uint64_t length=q((uintptr_t)path+0x10),capacity=q((uintptr_t)path+0x18);
 const char *name=capacity<=15 ? (const char *)path:(const char *)q((uintptr_t)path);
 if(length<10 || length>240 || capacity<length || !name) { shared->error=3;goto cleanup; }
 /* Native299CDF0 resolves this model to its archive path. Refuse another car. */
 int has_name=0;for(unsigned i=0;i+10<=length;i++)if(!memcmp(name+i,"FER_F50_95",10))has_name=1;
 if(!has_name) { shared->error=3;goto cleanup; }
 memcpy(shared->model_path,name,(size_t)length);shared->model_path[length]=0;
 ((void(*)(void *,const void *))(image+0x49CE5E0))(palette,path);palette_live=1;
 if(!palette[0] || palette[1]<palette[0] || (palette[1]-palette[0])!=4*0x50 || palette[2]<palette[1]) { shared->error=4;goto cleanup; }
 shared->palette_count=4;shared->selected_index=2;
 ((void *(*)(void *))(image+0x4910FE0))(stock);stock_live=1;
 const uint64_t guid[2]={0,0};
 ((void(*)(void *,unsigned,const void *,int,unsigned char))(image+0x4918610))(stock,342,guid,0x7FFFFFFF,0);
 uintptr_t source=q((uintptr_t)stock+8);
 if(!paint_map(source,&original,0)) { shared->error=5;goto cleanup; }
 shared->source_refs_before=u(source+0x30);
 if(!shared->source_refs_before || shared->source_refs_before>1000000 || q(q(source)+0x10)!=image+0x2A46A90 || q(q(source)+0x18)!=image+0x33219C0) { shared->error=5;goto cleanup; }
 clone_colour(work,stock,3);work_live=1;
 uintptr_t working=q((uintptr_t)work+8);
 if(!working || working==source || !paint_map(working,&painted,0) || painted.livery==original.livery || painted.map==original.map) { shared->error=6;goto cleanup; }
 for(unsigned i=0;i<18;i++)for(unsigned j=0;j<18;j++)if(painted.colour[i]==original.colour[j]) { shared->error=6;goto cleanup; }
 uint64_t ids[7];for(unsigned i=0;i<7;i++)ids[i]=painted.id[i];
 uintptr_t id_vector[3]={(uintptr_t)ids,(uintptr_t)(ids+7),(uintptr_t)(ids+7)};
 ((void(*)(void *,const void *,unsigned,const void *))(image+0x49366D0))((void *)painted.livery,id_vector,2,palette);
 shared->requested=1;
 if(!paint_map(working,&painted,2)) { shared->error=7;goto cleanup; }
 uintptr_t direct_stream=0;
 ((void *(*)(void *,void *,unsigned char))(image+0x4928660))((void *)(working+0xD0),&direct_stream,1);
 uintptr_t direct_type=q(direct_stream),direct_buffer=q(direct_stream+0x30);uint64_t direct_size=q(direct_stream+0x38);
 shared->working_stream_type=(uint32_t)(direct_type-image);
 int direct_ok=direct_type==image+0x6BC9360 && direct_buffer && direct_size>=24 && direct_size<=PAINT_PALETTE_MAX_BYTES &&
 read_exact(GetCurrentProcess(),direct_buffer,shared->working_payload,(SIZE_T)direct_size) &&
 *(uint32_t *)shared->working_payload==0x63726C76 && *(uint32_t *)(shared->working_payload+4)==2 && *(uint32_t *)(shared->working_payload+16)==342;
 if(direct_stream)((void(*)(void *))q(q(direct_stream)+0x18))((void *)direct_stream);
 if(!direct_ok) { shared->error=14;goto cleanup; }
 shared->working_payload_bytes=(uint32_t)direct_size;
 PaintMap work_after={0};shared->working_map_after_valid=paint_map(working,&work_after,-2);
 if(!shared->working_map_after_valid) { shared->error=15;goto cleanup; }
 for(unsigned i=0;i<18;i++)shared->working_indices_after[i]=work_after.index[i];
 shared->cache_present_before=q(working+0xD0+0x58)!=0;
 clone_colour(final,work,4);final_live=1;
 uintptr_t result=q((uintptr_t)final+8);
 unsigned reason=0;
 if(!result)reason|=1;
 if(result==working || result==source)reason|=2;
 shared->first_priority=u(result+0x88);if(shared->first_priority!=4)reason|=4;
 shared->first_map_valid=paint_map(result,&exported,-2);if(!shared->first_map_valid)reason|=8;
 if(exported.livery==painted.livery || exported.livery==original.livery)reason|=16;
 if(exported.map==painted.map || exported.map==original.map)reason|=32;
 if(shared->first_map_valid)for(unsigned i=0;i<18;i++) {
  shared->first_indices[i]=exported.index[i];
  if(exported.index[i]!=(i<7 ? 2:-1))reason|=64;
  for(unsigned j=0;j<18;j++)if(exported.colour[i]==painted.colour[j] || exported.colour[i]==original.colour[j])reason|=128;
 }
 shared->first_reason=reason;
 /* Diagnostic only: export structurally valid independent final payload even
  * when its CPU paint indices reverted to red. No speculative repair calls. */
 if(reason && reason!=64) { shared->error=8;goto cleanup; }
 shared->independent=1;shared->colours=exported.count;
 uintptr_t stream=q(result+0xA8),buffer=q(stream+0x30);uint64_t size=q(stream+0x38);
 if(q(stream)!=image+0x6BC9360 || !buffer || size<24 || size>PAINT_PALETTE_MAX_BYTES ||
 !read_exact(GetCurrentProcess(),buffer,shared->payload,(SIZE_T)size) ||
 *(uint32_t *)shared->payload!=0x63726C76 || *(uint32_t *)(shared->payload+4)!=2 ||
 *(uint32_t *)(shared->payload+16)!=342) { shared->error=9;goto cleanup; }
 shared->payload_bytes=(uint32_t)size;
 shared->source_unchanged=paint_map(source,&after,0) && !memcmp(&original,&after,sizeof(original));
 if(!shared->source_unchanged)shared->error=10;
cleanup:
 /* Always report original stock identity/indices, including failed stages. */
 if(stock_live && original.count==18) {
  uintptr_t source=q((uintptr_t)stock+8);
  shared->source_unchanged=paint_map(source,&after,0) && !memcmp(&original,&after,sizeof(original));
  if(!shared->source_unchanged && !shared->error)shared->error=10;
 }
 if(final_live)destroy_colour(final);
 if(work_live)destroy_colour(work);
 if(stock_live) {
  uintptr_t resource=q((uintptr_t)stock+8);shared->source_refs_after=u(resource+0x30);
  if(shared->requested && shared->source_refs_before!=shared->source_refs_after && !shared->error)shared->error=11;
  destroy_colour(stock);
 }
 if(palette_live)((void(*)(void *))(image+0x9D6CA0))(palette);
 if(path_live)((void(*)(void *))(image+0x4189F0))(path);
 shared->released=1;shared->detached=1;shared->status=1;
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
 (void)unused;WCHAR name[96];swprintf(name,96,L"Local\\FH6PaintPaletteProbeV3-%lu",GetCurrentProcessId());
 HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
 if(!shared || shared->magic!=PAINT_PALETTE_PROBE_MAGIC || shared->bytes!=sizeof(*shared))return 1;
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
