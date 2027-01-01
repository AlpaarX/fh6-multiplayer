/* Actual catalogue/popup headers with native boundaries mocked after live F50 proof. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "accounts/account_bar_locator.h"
enum { GARAGE_LIMIT=4096 };
static uintptr_t gf_image;
static uintptr_t fixture_address(unsigned);
static int owner=1,guard_ok=1,fail_alloc,fail_factory,fail_command,fail_binding;
static unsigned objects,selected,activated,query_calls,readiness_calls,closed;
static unsigned char pages[2][0x560];static unsigned char *page=pages[0];
static unsigned char original_row[0x90],original_source[0x170],original_command[0x90],provider_data[0x650];
static void *pending_source,*live_popup;
static int gf_context(void) { return owner; }
static int gf_page_valid(void *p) { return p==page && *(uintptr_t *)p==gf_image+0x7043360 && page[0x3e1]; }
static int gf_clone_guard(void) { return guard_ok; }
static void gf_retain(void *p) { if(p)++*(uint32_t *)((char *)p+8); }
static void gf_release(void *);
static int gf_count(void *list,uint32_t *count) { if(list!=original_row)return 0;*count=1;return 1; }
static int gf_get(void *list,uint32_t index,void **out) { if(list!=original_row || index)return 0;*out=original_row;gf_retain(*out);return 1; }
static int gf_model(void *row,uint32_t *model) { *model=*(uint32_t *)((char *)row+12);return *model!=0; }
static int gf_word(void *unused,uintptr_t at,uint64_t *out) { (void)unused;SIZE_T got;return ReadProcessMemory(GetCurrentProcess(),(void *)at,out,8,&got) && got==8; }
#define GARAGE_FILTER_ADDRESS(rva) fixture_address(rva)
#define GARAGE_CATALOG_NATIVE_GUARD() guard_ok
#define GARAGE_DELIVERY_POPUP_GUARD() guard_ok
#include "accounts/garage_catalog_native.h"
#include "accounts/garage_delivery_popup_native.h"
static void require(int yes,unsigned line) { if(!yes) { printf("catalog/popup fixture failure line %u\n",line);fflush(NULL);ExitProcess(2); } }
#define check(x) require(!!(x),__LINE__)
static void *make(size_t n,uintptr_t rva) { void *p=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,n);check(p);*(uintptr_t *)p=gf_image+rva;*(uint32_t *)((char *)p+8)=1;++objects;return p; }
static void drop(void *p) { --objects;HeapFree(GetProcessHeap(),0,p); }
static void function_destroy(void *p) { uintptr_t *v=*(uintptr_t **)p;((void (*)(void *,unsigned char))v[4])(p,0); }
static void gf_release(void *p)
{
 if(!p || --*(uint32_t *)((char *)p+8))return;
 uintptr_t type=*(uintptr_t *)p-gf_image;
 if(p==page || p==original_row || p==original_source || p==original_command) { check(0);return; }
 if(type==0x6E25248)gf_release(*(void **)((char *)p+0x80));
 else if(type==0x6C371E0)gf_release(*(void **)((char *)p+0x80));
 else if(type==0x6C37318)function_destroy((char *)p+0x28);
 else if(type==0x64B74E0)gf_release(*(void **)((char *)p+0x18));
 else if(type==0x6E285E8) { void *label=*(void **)((char *)p+0x20);if(label)gdp_label_release(label); }
 else check(type==0x6E4A060);
 drop(p);
}
static int select_row(void *p,void *row) { check(p==page && *(uintptr_t *)row==gf_image+0x6e25248);++selected;return 1; }
static void *provider(void *p) { check(p==page);return page+0x4e0; }
static void *type_value(void) { return (void *)1; }
static void *item_type(unsigned n) { check(n==0);return (void *)2; }
static void *allocate(size_t n,void *type) { (void)type;if(fail_alloc)return NULL;void *p=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,n);check(p);++objects;return p; }
static void *source_ctor(void *p) { *(uintptr_t *)p=gf_image+0x6e4a060;*(uint32_t *)((char *)p+8)=1;return p; }
static void source_query(void *source,void *receiver,const char *predicate) { check(receiver==page+0x4e0 && !strcmp(predicate,"1=1"));pending_source=source;++query_calls; }
static unsigned char ready(void *source) { check(source==pending_source);++readiness_calls;return 0; }
static unsigned char schema[40],table[0x30],cells[3][16];static uintptr_t table_rows[3];
static uint32_t models[3]={342,3176,342};
static void set_table(void)
{
 memset(schema,0,sizeof(schema));memcpy(schema,"ModelId",7);*(uint64_t *)(schema+16)=7;*(uint64_t *)(schema+24)=15;
 memset(table,0,sizeof(table));*(uintptr_t *)table=gf_image+0x6c94a30;
 *(void **)(table+8)=schema;*(void **)(table+16)=schema+40;*(void **)(table+0x20)=table_rows;*(void **)(table+0x28)=table_rows+3;
 for(unsigned i=0;i<3;i++) { memset(cells[i],0,16);cells[i][0]=2;*(uint64_t *)(cells[i]+8)=models[i];table_rows[i]=(uintptr_t)cells[i]; }
}
static void **row_factory(void *self,void **out,void *source,uint32_t index)
{
 check(self==source && source==pending_source && index<3);*out=NULL;if(fail_factory)return out;
 void *r=make(0x90,0x6e25248);*(uint32_t *)((char *)r+12)=models[index];*(void **)((char *)r+0x60)=source;*(uint32_t *)((char *)r+0x68)=index;*out=r;return out;
}
static void **owner_factory(void **out,void *container)
{
 void **iface=(void **)((char *)container+0x38);check(*iface);
 void *o=make(0x50,0x6c37318);*(uintptr_t *)((char *)o+0x20)=gf_image+0x6c37358;
 uintptr_t *vt=*(uintptr_t **)*iface;((void *(*)(void *,void *))vt[1])(*iface,(char *)o+0x28);
 function_destroy(*iface);*iface=NULL;*out=o;return out;
}
static void **command_factory(void **out,const void *name,uint32_t key,void *iface)
{
 check(name==original_command+0x58 && key==42);*out=NULL;if(fail_command)return out;
 void *owner_object=(char *)iface-0x20;gf_retain(owner_object);
 void *c=make(0x90,0x6c371e0);*(void **)((char *)c+0x80)=owner_object;*out=c;return out;
}
static uintptr_t label_table[4];
static void label_release(void *p) { if(!--*(uint32_t *)((char *)p+8))drop(p); }
static void *label_new(void) { void *p=make(16,0);*(uintptr_t *)p=(uintptr_t)label_table;return p; }
static void **label_lookup(void **out,void *space,uint32_t hash) { check(space==(void *)(gf_image+0x68f9e60) && hash==0xd603515e);*out=label_new();return out; }
static void **empty_label(void **out) { *out=label_new();return out; }
static void *collection_ctor(void *p) { *(uint32_t *)((char *)p+8)=1;return p; }
static void *enum_ctor(void *p,uint32_t value,void *label,const char *name,unsigned char b,void *description)
{
 check(value==0 && name==(const char *)(gf_image+0x651d2b0) && !b && !*(void **)description);
 *(uintptr_t *)p=gf_image+0x6e285e8;*(uint32_t *)((char *)p+8)=1;*(uint32_t *)((char *)p+0x48)=value;
 *(void **)((char *)p+0x20)=*(void **)label;gf_retain(*(void **)label);return p;
}
static void collection_insert(void *p,uint32_t index,void *item) { check(index==0);*(void **)((char *)p+0x18)=item;*(uint32_t *)((char *)p+0x10)=1;gf_retain(item); }
static uint32_t collection_count(void *iface) { return *(uint32_t *)((char *)iface-0x28+0x10); }
static void *popup_create(void *p,void *title,void *body,void *collection_iface)
{
 check(p==page && *(void **)title && *(void **)body);void *collection=(char *)collection_iface-0x30;
 live_popup=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,0x500);check(live_popup);
 *(uintptr_t *)live_popup=gf_image+0x70eaf38;((unsigned char *)live_popup)[0x3e1]=1;
 void *choice=*(void **)((char *)collection+0x18);gf_retain(choice);*(void **)((char *)live_popup+0x10)=choice;return live_popup;
}
static void popup_buttons(void *p,uint32_t n) { check(p==live_popup && n==6); }
static void popup_bind(void *p,uint32_t n,void *container,unsigned char close)
{
 check(p==live_popup && n==2 && close==1);if(fail_binding)return;
 void **iface=(void **)((char *)container+0x38);void *function=*iface;uintptr_t *vt=*(uintptr_t **)function;
 ((void *(*)(void *,void *))vt[1])(function,(char *)p+0x20);
 /* Initial setup must never forward activation, even if native binding reenters. */
 ((void (*)(void *))vt[2])((char *)p+0x20);
 function_destroy(function);*iface=NULL;
}
static void *popup_selected(void *p) { check(p==live_popup);return *(void **)((char *)p+0x10); }
static unsigned char popup_close(void *p)
{
 check(p==live_popup);++closed;
 if(*(void **)((char *)p+0x20))function_destroy((char *)p+0x20);
 gf_release(*(void **)((char *)p+0x10));HeapFree(GetProcessHeap(),0,p);live_popup=NULL;return 1;
}
static void native_free(void *p,size_t bytes) { (void)bytes;HeapFree(GetProcessHeap(),0,p); }
static uintptr_t fixture_address(unsigned rva)
{
 switch(rva) {
 case 0x4D6C910:return (uintptr_t)provider;
 case 0x42AA900:case 0x4693E0:return (uintptr_t)type_value;
 case 0x3C4FA00:return (uintptr_t)allocate;
 case 0x42A33B0:return (uintptr_t)source_ctor;
 case 0x42B1730:return (uintptr_t)source_query;
 case 0x4123500:return (uintptr_t)ready;
 case 0x40F15F0:return (uintptr_t)row_factory;
 case 0x3088A40:return (uintptr_t)owner_factory;
 case 0x30871C0:return (uintptr_t)command_factory;
 case 0x1821800:return (uintptr_t)label_lookup;
 case 0x18228D0:return (uintptr_t)empty_label;
 case 0x9822E0:return (uintptr_t)collection_ctor;
 case 0x414FA70:return (uintptr_t)item_type;
 case 0x4147630:return (uintptr_t)enum_ctor;
 case 0x9A9C70:return (uintptr_t)collection_insert;
 case 0x4EB450:return (uintptr_t)collection_count;
 case 0x4EA1B70:return (uintptr_t)popup_create;
 case 0x506F8E0:return (uintptr_t)popup_buttons;
 case 0x506F540:return (uintptr_t)popup_bind;
 case 0x50DBE50:return (uintptr_t)popup_selected;
 case 0x4E71590:return (uintptr_t)popup_close;
 case 0x42E0D0:return (uintptr_t)native_free;
 default:printf("unexpected native rva %x\n",rva);ExitProcess(3);return 0;
 }
}
static unsigned context_refs=1,context_drops,close_during_activation;
static void context_retain(void *p) { check(p==&context_refs);++context_refs; }
static void context_release(void *p) { check(p==&context_refs && context_refs>1);--context_refs;++context_drops; }
static int activate(void *p,void *native_page,void *popup) { check(p==&context_refs && native_page==page);++activated;if(close_during_activation)popup_close(popup);return 1; }
static void setup(void)
{
 gf_image=(uintptr_t)VirtualAlloc(NULL,0xb400000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);check(gf_image);
 *(uintptr_t *)page=gf_image+0x7043360;*(uint32_t *)(page+8)=1;page[0x3e1]=1;*(void **)(page+0x4d0)=original_row;
 *(uintptr_t *)(page+0x4e0)=gf_image+0x64d0f88;*(void **)(page+0x4f0)=provider_data;
 unsigned char *hub=(unsigned char *)gf_image+0x1000,*db=(unsigned char *)gf_image+0x2000;
 *(void **)(gf_image+0xa8ac0c8)=hub;*(uintptr_t *)hub=gf_image+0x6572530;*(void **)(hub+0x160)=db;*(uintptr_t *)db=gf_image+0x6c944b0;
 *(uintptr_t *)original_row=gf_image+0x6e25248;*(uint32_t *)(original_row+8)=1;*(void **)(original_row+0x60)=original_source;*(void **)(original_row+0x80)=original_command;
 *(uintptr_t *)original_source=gf_image+0x6e4a1d8;*(uint32_t *)(original_source+8)=1;
 *(uintptr_t *)original_command=gf_image+0x6c371e0;*(uint32_t *)(original_command+8)=1;*(uintptr_t *)(original_command+0x48)=gf_image+0x6c37290;
 *(uint64_t *)(original_command+0x68)=3;*(uint64_t *)(original_command+0x70)=15;*(uint32_t *)(original_command+0x78)=42;
 label_table[3]=(uintptr_t)label_release;set_table();gcf_configure(select_row);
}
void entry(void)
{
 setup();check(!gcf_tick(page) && query_calls==1 && gcf_state && !gcf_ready);
 check(*(uint32_t *)(page+8)==2 && *(uint32_t *)(original_command+8)==2);
 *(void **)((char *)pending_source+0xb8)=table; /* Completed future already consumed: C8=NULL. */
 check(gcf_tick(page)==1 && gcf_ready && readiness_calls==0 && gcf_state->count==3);
 check(gcf_tick(page)==0 && query_calls==1);
 void *a=NULL,*b=NULL;check(gcf_row(page,342,&a) && gcf_row(page,342,&b));
 check(a!=b && *(void **)((char *)a+0x80)!=*(void **)((char *)b+0x80));
 check(*(uint32_t *)((char *)a+0x68)==0 && gcf_live_callbacks==2);
 void *command=*(void **)((char *)a+0x80),*o=*(void **)((char *)command+0x80);gcf_invoke((char *)o+0x28);check(selected==1);
 void *none=(void *)1;check(!gcf_row(page,999,&none) && !none);
 fail_factory=1;check(!gcf_row(page,342,&none));fail_factory=0;
 unsigned before=objects;fail_command=1;check(!gcf_row(page,342,&none) && objects==before && gcf_live_callbacks==2);fail_command=0;
 gf_release(a);gf_release(b);gcf_finished(page);
 check(!gcf_state && !gcf_ready && !gcf_live_callbacks && objects==1 && *(uint32_t *)(page+8)==1 && *(uint32_t *)(original_command+8)==1);
 check(!gcf_cache_idle() && gcf_cache.source==pending_source && gcf_cache.data==table && gcf_cache.index && gcf_cache.count==3);
 void *cached_source=gcf_cache.source;GcfIndex *cached_index=gcf_cache.index;unsigned queries_before=query_calls;
 check(*(uint32_t *)((char *)cached_source+8)==1);
 /* Reopen a distinct page: reuse only source/index and rebuild page captures. */
 memcpy(pages[1],pages[0],sizeof(pages[0]));page=pages[1];
 check(gcf_tick(page)==1 && gcf_ready && gcf_cache_idle() && query_calls==queries_before);
 check(gcf_state->page==page && gcf_state->source==cached_source && gcf_state->index==cached_index && gcf_state->data==table && objects==1);
 check(*(uint32_t *)(pages[0]+8)==1 && *(uint32_t *)(page+8)==2 && *(uint32_t *)(original_command+8)==2);
 check(gcf_row(page,342,&a));command=*(void **)((char *)a+0x80);o=*(void **)((char *)command+0x80);
 check(((GcfFunction *)((char *)o+0x28))->page==pages[1] && ((GcfFunction *)((char *)o+0x28))->row==a);
 gcf_invoke((char *)o+0x28);check(selected==2);gf_release(a);gcf_finished(page);
 check(!gcf_live_callbacks && objects==1 && gcf_cache.source==cached_source && *(uint32_t *)(page+8)==1 && *(uint32_t *)(original_command+8)==1);
 /* A stale installed-table identity cannot be adopted; original query path wins. */
 *(void **)((char *)gcf_cache.source+0xB8)=NULL;
 check(!gcf_tick(page) && query_calls==queries_before+1 && !gcf_ready && gcf_cache_idle() && objects==1);
 gcf_finished(page);check(!objects && gcf_cache_idle());
 /* Invalidation releases exactly the detached source/index, on owner only. */
 check(!gcf_tick(page));*(void **)((char *)pending_source+0xB8)=table;check(gcf_tick(page)==1);gcf_finished(page);
 check(!gcf_cache_idle() && objects==1 && !gcf_live_callbacks && *(uint32_t *)(page+8)==1 && *(uint32_t *)(original_command+8)==1);
 owner=0;gcf_cache_clear();check(!gcf_cache_idle() && objects==1);owner=1;gcf_cache_clear();gcf_cache_clear();check(gcf_cache_idle() && !objects);
 /* Refuse malformed typed cells rather than creating an invented card. */
 check(!gcf_tick(page));cells[0][0]=1;*(void **)((char *)pending_source+0xb8)=table;
 check(!gcf_tick(page) && gcf_last_error==9);gcf_finished(NULL);check(objects==0);cells[0][0]=2;
 /* Correct provider is mandatory; NULL/wrong-typed receiver never reaches native query. */
 *(uintptr_t *)(page+0x4e0)=0;before=query_calls;check(!gcf_tick(page) && gcf_last_error==5 && query_calls==before);gcf_finished(NULL);
 *(uintptr_t *)(page+0x4e0)=gf_image+0x64d0f88;check(objects==0);
 fail_alloc=1;check(!gcf_tick(page) && gcf_last_error==6);fail_alloc=0;gcf_finished(NULL);
 check(!objects && *(uint32_t *)(page+8)==1 && *(uint32_t *)(original_command+8)==1);
 check(!gcf_tick(page));gcf_state->started=GetTickCount64()-30001;
 check(!gcf_tick(page) && gcf_last_error==8);gcf_finished(NULL);check(!objects);
 guard_ok=0;check(!gcf_tick(page) && gcf_last_error==1 && !gcf_state);guard_ok=1;
 check(gdp_open(page,&context_refs,context_retain,context_release,activate));
 check(live_popup && gdp_live_callbacks==1 && context_refs==2 && !activated);
 GdpFunction copied,moved;gdp_copy((char *)live_popup+0x20,&copied);gdp_copy(&copied,&moved);gdp_destroy(&copied,0);
 check(gdp_live_callbacks==2);popup_close(live_popup);check(context_refs==2 && !activated);
 gdp_destroy(&moved,0);check(context_refs==1 && !gdp_live_callbacks && objects==0);
 check(gdp_open(page,&context_refs,context_retain,context_release,activate));
 *(uint32_t *)((char *)*(void **)((char *)live_popup+0x10)+0x48)=6;gdp_invoke((char *)live_popup+0x20);check(!activated);
 *(uint32_t *)((char *)*(void **)((char *)live_popup+0x10)+0x48)=0;
 gdp_programmatic=1;gdp_invoke((char *)live_popup+0x20);gdp_programmatic=0;check(!activated);
 close_during_activation=1;gdp_invoke((char *)live_popup+0x20);check(activated==1 && context_refs==1 && !live_popup && !gdp_live_callbacks && objects==0);
 fail_binding=1;check(!gdp_open(page,&context_refs,context_retain,context_release,activate));fail_binding=0;
 check(context_refs==1 && !gdp_live_callbacks && !live_popup && objects==0);
 fail_alloc=1;check(!gdp_open(page,&context_refs,context_retain,context_release,activate));fail_alloc=0;
 guard_ok=0;check(!gdp_open(page,&context_refs,context_retain,context_release,activate));guard_ok=1;
 check(!objects && context_refs==1 && context_drops==3 && closed==3);
 VirtualFree((void *)gf_image,0,MEM_RELEASE);puts("native catalogue/popup lifecycle and detached ready-source cache fixtures passed");fflush(NULL);ExitProcess(0);
}
