/* Standalone native catalogue source/row lifecycle; no page or code modification. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include "native/process_support.h"
#include "catalog_independent_source_probe.h"
_Static_assert(sizeof(CatalogIndependentSourceProbeShared)==6776,"Independent-source report ABI");
#include "accounts/account_bar_locator.h"
#include "catalog_source_probe_guards.h"
#include "garage_thumbnail_cells_native.h"
static uintptr_t image,source,row,page,provider,second_source,current_source;
static CatalogIndependentSourceProbeShared *shared;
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
static int read(uintptr_t at,void *out,SIZE_T bytes) {
 return at>=0x10000 && at<UINT64_C(0x800000000000) && bytes<=4096 &&
 at<=UINTPTR_MAX-bytes && read_exact(GetCurrentProcess(),at,out,bytes);
}
static int name_matches(uintptr_t schema,const char *name) {
 unsigned char value[32];if(!read(schema,value,32))return 0;
 uint64_t length=0,capacity=0;memcpy(&length,value+16,8);memcpy(&capacity,value+24,8);
 size_t want=strlen(name);if(length!=want || length>capacity || capacity>65536)return 0;
 unsigned char text[64];if(want>sizeof(text))return 0;
 if(capacity<=15)memcpy(text,value,want);else { uintptr_t chars=0;memcpy(&chars,value,8);if(!read(chars,text,want))return 0; }
 for(unsigned i=0;i<want;i++)if((text[i]|32)!=(unsigned char)(name[i]|32))return 0;return 1;
}
static int capture_table(CatalogIndependentTable *t,uintptr_t src) {t->source=src;t->source_vt=q(src)-image;
 t->table=q(src+0xB8);if(!t->table)return 0;
 if(q(t->table)!=image+0x6C94A30)return -1;
 t->table_vt=q(t->table)-image;
 uintptr_t begin=q(t->table+8),end=q(t->table+16),rows=q(t->table+0x20),rows_end=q(t->table+0x28);
 if(!begin || end<=begin || (end-begin)%40 || (end-begin)/40>512 || !rows || rows_end<=rows ||
 (rows_end-rows)%8 || (rows_end-rows)/8>16384)return -1;
 t->schema=begin;t->row_array=rows;t->column_count=(uint32_t)((end-begin)/40);t->row_count=(uint32_t)((rows_end-rows)/8);
 static const char *names[3]={"ModelId","BigThumbnail","SmallThumbnail"};
 for(unsigned c=0;c<3;c++) { t->column[c]=UINT32_MAX;
  for(unsigned i=0;i<t->column_count;i++)if(name_matches(begin+i*40,names[c])) {
   if(t->column[c]!=UINT32_MAX)return -1;t->column[c]=i;
  }
  if(t->column[c]==UINT32_MAX || !read(begin+t->column[c]*40,t->column_metadata[c],40))return -1;
 }
 for(unsigned i=0;i<t->row_count;i++) {
  uintptr_t record=q(rows+i*8);unsigned char cell[16];if(!read(record+t->column[0]*16,cell,16))return -1;
  uint64_t model=0;memcpy(&model,cell+8,8);if(cell[0]!=2)return -1;
  if(model==342) { ++t->model_matches;t->row_index=i;t->record=record; }
 }
 if(t->model_matches!=1)return -1;
 for(unsigned c=0;c<2;c++) {
  CatalogIndependentCell *v=t->thumbnail+c;v->cell=t->record+t->column[c+1]*16;
  if(!read(v->cell,v->raw,16) || v->raw[0]!=4)return -1;
  memcpy(&v->object,v->raw+8,8);if(!read(v->object,v->object_bytes,32))return -1;
  memcpy(&v->length,v->object_bytes+16,8);memcpy(&v->capacity,v->object_bytes+24,8);
  if(v->length>512 || v->length>v->capacity || v->capacity>65536)return -1;
  v->buffer=v->capacity<=15 ? v->object:q(v->object);
  if(v->length && !read(v->buffer,v->text,(SIZE_T)v->length))return -1;
  v->pointed64_read=read(v->object,v->pointed64,64);
 }
 t->captured=1;return 1;
}
static void action(void) {
 if(!context()) { shared->error=2;return; }shared->owner_thread=owner();
 if(phase==1) {
  if(retired)return;stage(10);if(!pin_page()) { shared->error=15;return; }
  row=q(page+0x4C0);if(!row || q(row)!=image+0x6E25248 || !*(uint32_t *)(row+8)) { row=0;shared->error=20;return; }
  ++*(uint32_t *)(row+8);shared->row=row;
  current_source=q(row+0x60);
  if(!current_source || q(current_source)!=image+0x6E4A060 || !*(uint32_t *)(current_source+8)) { current_source=0;shared->error=21;return; }
  ++*(uint32_t *)(current_source+8);
  shared->current_row_index=*(uint32_t *)(row+0x68);
  for(unsigned i=0;i<32;i++)shared->table_methods[i]=q(image+0x6C94A30+i*8)-image;
  if(shared->table_methods[0x78/8]!=0x350A990) { shared->error=22;return; }
  uintptr_t hub=q(image+0xA8AC0C8),db=hub ? q(hub+0x160):0;
  if(!hub || q(hub)!=image+0x6572530 || !db || q(db)!=image+0x6C944B0) { shared->error=3;return; }
  for(unsigned i=0;i<2;i++) {
   stage(20+i);void *type=((void *(*)(void))(image+0x42AA900))();
   void *memory=((void *(*)(size_t,void *))(image+0x3C4FA00))(0x170,type);
   if(!memory) { shared->error=4;return; }
   uintptr_t created=(uintptr_t)((void *(*)(void *))(image+0x42A33B0))(memory);
   if(i==0)source=created;else second_source=created;
   shared->tables[i].source=created;
   if(created!=(uintptr_t)memory || q(created)!=image+0x6E4A060 || !*(uint32_t *)(created+8) || *(uint16_t *)(created+0x148)) { shared->error=5;return; }
   stage(30+i);shared->query_entered++;
   ((void(*)(void *,void *,const char *))(image+0x42B1730))((void *)created,(void *)provider,"Garage.ModelId=342");
   shared->query_returned++;
  }
  shared->status=1;stage(40);
 } else if(phase==2) {
  stage(50);++shared->polls;
  if(!source || !second_source || !current_source || q(page+0x4C0)!=row) { shared->error=23;return; }
  uintptr_t sources[3]={source,second_source,current_source};
  for(unsigned i=0;i<3;i++) {
   if(q(sources[i])!=image+0x6E4A060) { shared->error=6;return; }
   if(!q(sources[i]+0xB8)) {
    uintptr_t future=q(sources[i]+0xC8);
    if(future && q(future)==image+0x6C95EA8)((unsigned char(*)(void *))(image+0x4123500))((void *)sources[i]);
   }
   if(!shared->tables[i].captured) { int got=capture_table(shared->tables+i,sources[i]);if(got<0) { shared->error=7;return; }if(!got)return; }
  }
  if(shared->current_row_index!=shared->tables[2].row_index) { shared->error=24;return; }
  uint32_t alias=0;
  for(unsigned i=0;i<3;i++)for(unsigned j=i+1;j<3;j++) {
   CatalogIndependentTable *a=shared->tables+i,*b=shared->tables+j;
   if(a->source==b->source)alias|=1;
   if(a->table==b->table)alias|=2;
   if(a->row_array==b->row_array)alias|=4;
   if(a->record==b->record)alias|=8;
   for(unsigned c=0;c<2;c++) {
    if(a->thumbnail[c].cell==b->thumbnail[c].cell)alias|=16;
    if(a->thumbnail[c].object==b->thumbnail[c].object)alias|=32;
    if(a->thumbnail[c].buffer==b->thumbnail[c].buffer)alias|=64;
   }
  }
  for(unsigned i=0;i<6;i++)for(unsigned j=0;j<i;j++) {
   CatalogIndependentCell *a=&shared->tables[i/2].thumbnail[i%2],*b=&shared->tables[j/2].thumbnail[j%2];
   if(a->cell==b->cell || a->object==b->object || a->buffer==b->buffer || a->object==b->buffer || a->buffer==b->object)alias|=128;
  }
  shared->alias_mask=alias;shared->independent=!alias;if(alias)shared->error=25;
  if(!shared->error) {
   GarageThumbnailTableRow input[3]={{shared->tables[0].table,shared->tables[0].row_index},
    {shared->tables[2].table,shared->tables[2].row_index},{shared->tables[1].table,shared->tables[1].row_index}};
   GarageThumbnailCellEvidence *evidence=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*evidence));
   if(!evidence) { shared->error=26;return; }
   shared->mutation_pass=gtc_prepare(image,input,"game:\\media\\FH6MP_Preview\\f50-yellow-83e4096e.webp",evidence);
   shared->strings_assigned=evidence->assigned;HeapFree(GetProcessHeap(),0,evidence);
   if(!shared->mutation_pass || shared->strings_assigned!=2)shared->error=27;
   else if(capture_table(&shared->private_after,source)!=1)shared->error=28;
  }
  shared->status=2;stage(60);
 } else {
  stage(70);shared->cleanup_thread=GetCurrentThreadId();
  if(second_source) { release(second_source);second_source=0;++shared->sources_released; }
  if(source) { release(source);source=0;++shared->sources_released; }
  if(current_source) { release(current_source);current_source=0;shared->current_source_released=1; }
  if(row) { release(row);row=0;shared->row_released=1; }
  if(page) { release(page);page=provider=0;shared->page_released=1; }stage(80);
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
 (void)ignored;WCHAR name[96];swprintf(name,96,L"Local\\FH6CatalogIndependentSourceProbeV1-%lu",GetCurrentProcessId());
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
 shared->finished_ms=GetTickCount64();MemoryBarrier();shared->status=shared->row_released && shared->sources_released==2 && shared->current_source_released && shared->page_released && !inflight ? 3:4;
 /* Queued function code and mapped report remain resident. */
 return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
 (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);HANDLE t=CreateThread(NULL,0,worker,NULL,0,NULL);if(t)CloseHandle(t); }return TRUE;
}
