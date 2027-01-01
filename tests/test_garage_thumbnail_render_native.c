/* Post-live-proof actual cache/parser/key lifecycle; no FH6 process access. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "accounts/garage_presentation.h"
#include "vehicles/remote_model.h"
static RemoteModelApi gdn_api;
static uintptr_t gf_image;
static int gf_context(void) {return 1;}
static int gdn_read(uintptr_t p,void *o,size_t n) {SIZE_T got;return ReadProcessMemory(GetCurrentProcess(),(void *)p,o,n,&got)&&got==n;}
static uintptr_t gdn_q(uintptr_t p) {uintptr_t q=0;gdn_read(p,&q,8);return q;}
#define GARAGE_FILTER_ADDRESS(rva) (gf_image+(rva))
#include "accounts/garage_paint_native.h"
#include "tools/native/garage_thumbnail_memory.h"
static int fixture_owner(uintptr_t image) {(void)image;return 1;}
#define gtm_owner fixture_owner
#include "accounts/garage_thumbnail_render_native.h"
#define check(x) do {if(!(x)){printf("render fixture failed at %u\n",(unsigned)__LINE__);fflush(NULL);ExitProcess(2);}}while(0)
static void le32(unsigned char *p,uint32_t x) {for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(x>>(8*i));}
static unsigned make_webp(unsigned char p[64],unsigned kind,unsigned w,unsigned h) {
 memset(p,0,64);memcpy(p,"RIFF",4);memcpy(p+8,"WEBP",4);
 unsigned size=kind==0?5:10;memcpy(p+12,kind==0?"VP8L":kind==1?"VP8 ":"VP8X",4);le32(p+16,size);
 if(!kind){uint32_t bits=(w-1)|((h-1)<<14);p[20]=0x2f;le32(p+21,bits);}
 else if(kind==1){p[23]=0x9d;p[24]=1;p[25]=0x2a;p[26]=(unsigned char)w;p[27]=(unsigned char)(w>>8);p[28]=(unsigned char)h;p[29]=(unsigned char)(h>>8);}
 else {le32(p+24,w-1);p[27]=0;le32(p+27,h-1);}
 unsigned count=20+size+(size&1);le32(p+4,count-8);return count;
}
static const char *lookup_name="FER_F50_95";static unsigned destroys;
static void *name_lookup(void *builder,void *out,uint32_t model) {(void)builder;(void)model;unsigned char *p=out;size_t n=strlen(lookup_name);memcpy(p,lookup_name,n+1);*(uint64_t *)(p+16)=n;*(uint64_t *)(p+24)=15;return out;}
static void name_destroy(void *p) {(void)p;++destroys;}
void entry(void) {
 unsigned char p[64],q[128];unsigned n=make_webp(p,0,670,376);check(gtr_webp(p,n));
 check(!gtr_webp(p,n-1));p[4]++;check(!gtr_webp(p,n));p[4]--;
 p[24]|=0x20;check(!gtr_webp(p,n));p[24]&=~0x20;
 make_webp(p,0,669,376);check(!gtr_webp(p,n));n=make_webp(p,1,670,376);check(gtr_webp(p,n));p[20]|=1;check(!gtr_webp(p,n));
 n=make_webp(p,0,670,376);memcpy(q,p,n);memcpy(q+n,p+12,n-12);le32(q+4,2*n-20);check(!gtr_webp(q,2*n-12));
 unsigned x=make_webp(q,2,670,376);memcpy(q+x,p+12,n-12);le32(q+4,x+n-20);check(gtr_webp(q,x+n-12));q[24]--;check(!gtr_webp(q,x+n-12));
 gdn_api.name=(void *)name_lookup;gdn_api.string_destroy=name_destroy;
 check(gtr_model_name_valid(342));lookup_name="NUL_MISSING";check(!gtr_model_name_valid(999));lookup_name="bad-name";check(!gtr_model_name_valid(342));lookup_name="";check(!gtr_model_name_valid(342));check(destroys==4);
 /* Use a uniquely owned temp folder, never the player's persistent cache. */
 DWORD len=GetTempPathW(GTR_PATH,gtr.base_w);check(len && len+64<GTR_PATH);WCHAR suffix[64];swprintf(suffix,64,L"FH6MP_fixture_%lu\\",GetCurrentProcessId());wcscat(gtr.base_w,suffix);check(gtr_directory(gtr.base_w));
 check(WideCharToMultiByte(CP_UTF8,0,gtr.base_w,-1,gtr.base,GTR_PATH,NULL,NULL));
 n=make_webp(p,0,670,376);check(!gtr_cached(342,2));check(gtr_write(342,2,p,n));check(gtr_cached(342,2));check(!gtr_cached(342,1));
 check(gtr_write(342,2,"invalid",7));check(!gtr_cached(342,2));check(gtr_write(342,2,p,n));
 gtr.entries=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,GTR_KEYS*sizeof(*gtr.entries));check(gtr.entries);gtr.epoch=1;
 unsigned a=gtr_find(342,2,1),b=gtr_find(342,1,1),c=gtr_find(3176,2,1);check(a!=b && b!=c && a!=c && gtr_find(342,2,1)==a && gtr.keys==3);
 GarageEntry car={.model=342,.paint_kind=1,.paint_index=2};char uri[256];check(!gtr_uri(&car,uri));gtr.entries[a].state=GTR_READY;gtr.entries[a].wanted=1;
 check(gtr_uri(&car,uri) && !strcmp(uri,"game:\\media\\fh6mp_live\\v2-b8c18ec8-m342-f2.webp"));++gtr.epoch;check(!gtr_uri(&car,uri));car.paint_kind=0;check(!gtr_uri(&car,uri));
 /* Unavailable native manager must remain pending before allocating sources. */
 gtr.image=0x140000000;check(!gtr_native_ready(gtr.image));check(!gtr.description && gtr_idle());
 check(gtr_tick(gtr.image,0,NULL));check(gtr_idle() && !gtr.entries && !gtr.pixels && !gtr.keys);
 GaragePresentation *view=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*view));check(view);
 view->ready=1;view->count=1;view->generation=1;view->revision=1;view->deadline=GetTickCount64()+60000;
 view->cars[0]=(GarageEntry){.model=342,.paint_kind=1,.paint_index=1};view->cars[0].id[0]=1;gtr.guard=1;
 check(gtr_tick(gtr.image,1,view));unsigned pending=gtr_find(342,1,0);check(pending<GTR_KEYS && gtr.entries[pending].state==GTR_PENDING && gtr.entries[pending].cache_checked && gtr_idle());
 /* A cache file appearing after the first lookup must not be polled per frame. */
 check(gtr_write(342,1,p,n));for(unsigned i=0;i<5;i++)check(gtr_tick(gtr.image,1,view) && gtr.entries[pending].state==GTR_PENDING && !gtr.description);
 check(gtr_tick(gtr.image,0,NULL));view->cars[0].paint_index=2;
 check(gtr_tick(gtr.image,1,view) && gtr_uri(view->cars,uri) && gtr_status().ready==1 && gtr_idle());
 view->deadline=0;check(gtr_tick(gtr.image,1,view) && !gtr.entries && gtr_idle());HeapFree(GetProcessHeap(),0,view);
 WCHAR extra[GTR_PATH];check(gtr_path(342,1,extra));check(DeleteFileW(extra));
 WCHAR path[GTR_PATH];check(gtr_path(342,2,path));check(DeleteFileW(path));check(RemoveDirectoryW(gtr.base_w));
 puts("thumbnail renderer: bounded VP8/VP8L/VP8X validation, private cache round-trip/corruption, model lookup cleanup, key/epoch isolation, pending cache-once frames, warm cache/auth-expiry cleanup PASS");fflush(NULL);ExitProcess(0);
}
