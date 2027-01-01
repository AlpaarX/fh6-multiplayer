/* Post-proof lifecycle regression: actual gct query/readiness state with native
 * query, mount, and typed-string boundary callees isolated in this process. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "accounts/garage_filter.h"
#define GPM_FAST_VERIFY 1
#include "tools/native/thumbnail_private_mount.h"
#include "tools/native/garage_thumbnail_cells_native.h"
#define check(x) do { if(!(x)) { printf("thumbnail readiness fixture failed at %u\n",(unsigned)__LINE__);fflush(NULL);ExitProcess(2); } } while(0)
static uintptr_t gf_image=UINT64_C(0x140000000);
static unsigned owner=1,mount_calls,close_calls,query_calls,prepare_calls,sources_live,sources_freed,manager_refs=1;
static unsigned fail_prepare,fail_mount,image_ready=1,fallback_calls,expected_model=342,expected_index=2;
static unsigned uri_version=2;
static unsigned char page[0x520],manager[0x30],data[3][0x30];
static void *sources[2];
static uint64_t clock_us=100;
static uint64_t gf_clock_us(void) { return ++clock_us; }
static int gf_context(void) { return owner; }
static int gf_page_valid(void *p) { return p==page; }
static uintptr_t gdn_q(uintptr_t at) { uintptr_t v=0;SIZE_T got=0;ReadProcessMemory(GetCurrentProcess(),(void *)at,&v,8,&got);return v; }
static void gf_retain(void *p) { if(p)++*(uint32_t *)((char *)p+8); }
static void gf_release(void *p) {
 if(!p || --*(uint32_t *)((char *)p+8))return;
 check(*(uintptr_t *)p==gf_image+0x6E4A060 && sources_live);--sources_live;++sources_freed;HeapFree(GetProcessHeap(),0,p);
}
typedef struct { uint32_t model,index; } Index;
static struct { void *page,*data,*source;Index *index;uint32_t count,rows_count;struct {void *row,*source;} rows[8]; } catalogue,*gcf_state=&catalogue;
static int gcf_ready;
static unsigned catalogue_finishes;
static void gcf_finished(void *p) { (void)p;++catalogue_finishes;gcf_state=NULL;gcf_ready=0; }
#define GCF_ROW_LIMIT 8
static int gcf_registered_row(void *row) {(void)row;return 0;}
static int gcf_row(void *p,uint32_t model,void **out) {check(p==page && model==expected_model);++fallback_calls;*out=page;return 1;}
static int gcf_command(void *row) { (void)row;return 0; }
static int gf_model(void *row,uint32_t *model) { (void)row;(void)model;return 0; }
static int fixture_mount_guard(uintptr_t image) { check(image==gf_image);return 1; }
static uint32_t fixture_mount_ref(uintptr_t image,uintptr_t fs,int add) { check(image==gf_image && fs==(uintptr_t)manager);return add ? ++manager_refs:--manager_refs; }
static int fixture_mount_open(uintptr_t image,ThumbnailPrivateMount *state,const char *base) { check(!strcmp(base,"fixture-base"));++mount_calls;memset(state,0,sizeof(*state));state->image=image;state->manager=(uintptr_t)manager;state->filesystem=1;state->registered=1;return !fail_mount; }
static int fixture_mount_close(ThumbnailPrivateMount *state) { ++close_calls;state->filesystem=0;state->removed=state->released=1;return 1; }
static int fixture_prepare(uintptr_t image,const GarageThumbnailTableRow input[3],uint32_t model,const char *uri,GarageThumbnailCellEvidence *out) {
 char expected[256];snprintf(expected,sizeof(expected),"game:\\media\\fh6mp_live\\v%u-b8c18ec8-m%u-f%u.webp",uri_version,expected_model,expected_index);
 check(image==gf_image && model==expected_model && !strcmp(uri,expected));++prepare_calls;
 check(input[0].table==(uintptr_t)data[1] && !input[0].row && input[1].table==(uintptr_t)data[0] && input[1].row==(expected_model==342?1u:0u) && input[2].table==(uintptr_t)data[2] && !input[2].row);
 memset(out,0,sizeof(*out));out->assigned=2;return !fail_prepare;
}
#define gpm_guard fixture_mount_guard
#define gpm_ref fixture_mount_ref
#define gpm_open_base fixture_mount_open
#define gpm_close fixture_mount_close
#define gtc_prepare_model fixture_prepare
static int gtr_uri(const GarageEntry *car,char uri[256]) {if(!image_ready || car->paint_kind!=1)return 0;snprintf(uri,256,"game:\\media\\fh6mp_live\\v%u-b8c18ec8-m%u-f%u.webp",uri_version,car->model,car->paint_index);return 1;}
static const char *gtr_base(void) {return "fixture-base";}
static uintptr_t address(unsigned);
#define GARAGE_FILTER_ADDRESS(rva) address(rva)
#include "accounts/garage_thumbnail_catalog_native.h"
static void *provider(void *p) { check(p==page);return page+0x4E0; }
static void *type(void) { return (void *)1; }
static void *allocate(size_t bytes,void *kind) { check(bytes==0x170 && kind==(void *)1);void *p=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,bytes);check(p);++sources_live;return p; }
static void *ctor(void *p) { *(uintptr_t *)p=gf_image+0x6E4A060;*(uint32_t *)((char *)p+8)=1;return p; }
static void query(void *source,void *receiver,const char *sql) { char expected[80];snprintf(expected,sizeof(expected),"Garage.ModelId=%u",expected_model);check(receiver==page+0x4E0 && !strcmp(sql,expected) && query_calls<2);sources[query_calls++]=source; }
static uintptr_t address(unsigned rva) {
 switch(rva) { case 0x4D6C910:return (uintptr_t)provider;case 0x42AA900:return (uintptr_t)type;case 0x3C4FA00:return (uintptr_t)allocate;case 0x42A33B0:return (uintptr_t)ctor;case 0x42B1730:return (uintptr_t)query;default:check(0);return 0; }
}
static Index index_rows[2]={{342,1},{3176,0}};
static void reset(GaragePresentation *view) {
 check(!gct && !gct_cache && !sources_live && manager_refs==1);mount_calls=close_calls=query_calls=prepare_calls=sources_freed=0;fail_prepare=fail_mount=0;image_ready=1;fallback_calls=0;expected_model=342;expected_index=2;uri_version=2;
 memset(&catalogue,0,sizeof(catalogue));catalogue.page=page;catalogue.data=data[0];catalogue.index=index_rows;catalogue.count=2;gcf_state=&catalogue;gcf_ready=0;
 memset(view,0,sizeof(*view));view->count=1;view->cars[0].model=342;view->cars[0].paint_kind=1;view->cars[0].paint_index=2;
 memset(sources,0,sizeof(sources));
}
static void install(void) { check(query_calls==2);*(void **)((char *)sources[0]+0xB8)=data[1];*(void **)((char *)sources[1]+0xB8)=data[2]; }
static void clean(void) {
 unsigned ready=0;for(unsigned i=0;i<gct->count;i++)if(gct->entries[i].ready && !gct->entries[i].failed)++ready;
 gct_finished(page);check((gct_cache ? gct_cache->count:0)==ready);
 gct_cache_clear();check(gct_idle() && !sources_live && sources_freed==2 && manager_refs==1 && close_calls==1);
}
void entry(void) {
 check(VirtualAlloc((void *)(gf_image+0xA8A0000),0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
 *(uintptr_t *)manager=gf_image+0x6B9B490;*(uintptr_t *)(gf_image+0xA8AEF68)=(uintptr_t)manager;*(uintptr_t *)(page+0x4E0)=gf_image+0x64D0F88;
 for(unsigned i=0;i<3;i++)*(uintptr_t *)data[i]=gf_image+0x6C94A30;
 GaragePresentation *view=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*view));check(view);
 reset(view);view->cars[0].paint_kind=0;check(!gct_tick(page,view) && !gct && !query_calls && gct_presentation_ready(page,view));
 reset(view);image_ready=0;check(!gct_tick(page,view) && !query_calls && !mount_calls && gct_presentation_ready(page,view));void *fallback=NULL;check(gct_row(page,view->cars,&fallback) && fallback==page && fallback_calls==1);gct_finished(page);
 reset(view);check(!gct_tick(page,view) && gct && !gcf_ready && query_calls==2 && mount_calls==1 && manager_refs==2);
 check(!gct_presentation_ready(page,view));install();
 check(!gct_tick(page,view) && !prepare_calls && !gct->ready && query_calls==2);
 gcf_ready=1;check(gct_tick(page,view)==1 && prepare_calls==1 && gct->ready && sources_live==1 && sources_freed==1);
 check(gct_presentation_ready(page,view));
 check(gct_tick(page,view)==1);gct_applied(page);
 for(unsigned i=0;i<5;i++)check(!gct_tick(page,view) && query_calls==2 && prepare_calls==1 && mount_calls==1);
 clean();
 /* Leaving before either future installs releases both pending sources and
  * private mount; preparation failure publishes only the stock fallback. */
 reset(view);check(!gct_tick(page,view));clean();
 reset(view);check(!gct_tick(page,view));install();gcf_ready=1;fail_prepare=1;
 check(!gct_tick(page,view) && gct->entries[0].failed && gct_presentation_ready(page,view));
 check(!gct_tick(page,view) && prepare_calls==1);fallback=NULL;check(gct_row(page,view->cars,&fallback) && fallback==page && fallback_calls==1);clean();
 reset(view);fail_mount=1;check(!gct_tick(page,view) && gct->failed && !query_calls && manager_refs==2);
 check(gct_presentation_ready(page,view));fallback=NULL;check(gct_row(page,view->cars,&fallback) && fallback==page && fallback_calls==1);
 gct_finished(page);check(gct_idle() && !sources_live && manager_refs==1 && close_calls==1);
 reset(view);expected_model=3176;expected_index=0;view->cars[0].model=3176;view->cars[0].paint_index=0;check(!gct_tick(page,view));install();gcf_ready=1;check(gct_tick(page,view) && prepare_calls==1 && gct_find(3176,0,0)->ready && !gct_find(342,2,0));clean();
 check(catalogue_finishes==6);
 /* Cache has one immutable source owner after page state and scoped mount
  * disappear. A matching reopen needs neither query nor witness nor mutation. */
 for(unsigned scenario=0;scenario<3;scenario++) {
  reset(view);check(!gct_tick(page,view));install();gcf_ready=1;check(gct_tick(page,view));
  void *cached_source=gct->entries[0].source;unsigned prepares=prepare_calls;
  gct_finished(page);
  check(!gct && !gcf_state && close_calls==1 && manager_refs==1 && sources_live==1 && sources_freed==1);
  check(gct_cache && gct_cache->count==1 && gct_cache->entries[0].source==cached_source);
  check(*(uint32_t *)((char *)cached_source+8)==1 && !catalogue.rows_count);
  owner=0;gct_cache_clear();check(gct_cache && sources_live==1);owner=1;
  catalogue.page=page;gcf_state=&catalogue;gcf_ready=1;query_calls=0;memset(sources,0,sizeof(sources));
  if(scenario==1)uri_version=3; /* Changed immutable image URI must not reuse. */
  if(scenario==2)*(uintptr_t *)cached_source=0; /* Invalid native type must not reuse. */
  if(!scenario) {
   check(gct_tick(page,view) && gct->entries[0].ready && gct->entries[0].source==cached_source);
   check(!gct->entries[0].witness && !query_calls && prepare_calls==prepares && mount_calls==2 && manager_refs==2);
   check(*(uint32_t *)((char *)cached_source+8)==2);
   check(gct_presentation_ready(page,view));gct_applied(page);check(!gct_tick(page,view));
  } else {
   check(!gct_tick(page,view) && !gct->entries[0].ready && query_calls==2 && sources_live==3 && mount_calls==2);
   fallback=NULL;check(gct_row(page,view->cars,&fallback) && fallback==page);
  }
  if(scenario==2)*(uintptr_t *)cached_source=gf_image+0x6E4A060;
  gct_finished(page);check(!gct && manager_refs==1 && close_calls==2 && sources_live==1);
  gct_cache_clear();check(!gct_cache && !sources_live && sources_freed==(scenario ? 4u:2u));
 }
 HeapFree(GetProcessHeap(),0,view);VirtualFree((void *)(gf_image+0xA8A0000),0,MEM_RELEASE);
 puts("thumbnail readiness: concurrent queries, readiness gate, ready-only detached cache, query-free reopen, URI/type refusal, owner-only clear and balanced mount/source cleanup PASS");fflush(NULL);ExitProcess(0);
}
