/* Actual presentation getter/lifetime header, isolated native API boundaries.
 * No game process discovery, save data, native input, or network traffic. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "accounts/garage_filter.h"
#include "accounts/account_bar_locator.h"
#define check(x) do {if(!(x)){printf("car bar fixture failed at %u\n",(unsigned)__LINE__);fflush(NULL);ExitProcess(2);}}while(0)
static uintptr_t gf_image=UINT64_C(0x140000000);
static unsigned owner=1,lookup_failed,string_fail,notifications,original_calls,strings,boxes,reenter;
static unsigned char bars[2][0x100];static void *located=bars[0];
typedef struct {uintptr_t vt;uint32_t refs,pad;unsigned kind;uint32_t integer;float floating;char text[256];} Object;
static Object objects[64];static unsigned used;
static int gf_context(void){return owner;}
static int gdn_read(uintptr_t at,void *out,SIZE_T n){SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),(void *)at,out,n,&got)&&got==n;}
static uintptr_t gdn_q(uintptr_t at){uintptr_t v=0;gdn_read(at,&v,8);return v;}
static int gf_word(void *ctx,uintptr_t at,uint64_t *out){(void)ctx;return gdn_read(at,out,8);}
static void gf_retain(void *p){if(p)++*(uint32_t *)((char *)p+8);}
static void gf_release(void *p){if(p){uint32_t *refs=(void *)((char *)p+8);check(*refs);--*refs;}}
static int fixture_locate(AccountBarSearch *s){s->failed=lookup_failed;s->bar=(uintptr_t)located;return located&&!lookup_failed;}
#define account_bar_locate fixture_locate
static uintptr_t address(unsigned);
#define GARAGE_FILTER_ADDRESS(rva) address(rva)
static void gf_notify(void *,void *);
#include "accounts/garage_car_bar_native.h"
static Object *object(unsigned kind){check(used<64);Object *o=&objects[used++];memset(o,0,sizeof(*o));o->refs=1;o->kind=kind;return o;}
static void **box_uint(void **out,const uint32_t *value){Object *o=object(1);o->integer=*value;*out=o;++boxes;return out;}
static void **box_float(void **out,const float *value){Object *o=object(2);o->floating=*value;*out=o;++boxes;return out;}
static void **string_new(void **out,const char *uri){++strings;*out=NULL;if(!string_fail){Object *o=object(3);o->vt=gf_image+0x6C11170;strcpy(o->text,uri);*out=o;}return out;}
static void **original(void **out,void *property,void *receiver){check(receiver==bars[0]||receiver==bars[1]);check(property);++original_calls;*out=NULL;return out;}
static uintptr_t address(unsigned rva){
 if(rva==0x453AF0)return (uintptr_t)box_uint;
 if(rva==0x5511C0)return (uintptr_t)box_float;
 if(rva==0x3CC7810)return (uintptr_t)string_new;
 for(unsigned i=0;i<4;i++)if(rva==gcb_getters[i])return (uintptr_t)original;
 check(0);return 0;
}
static void gf_notify(void *bar,void *property){
 check(bar==bars[0]||bar==bars[1]);++notifications;
 if(reenter){check(!gcb_tick(0,NULL,0,0,NULL));}
 unsigned i=0;for(;i<4;i++)if(property==(void *)(gf_image+gcb_descriptors[i]))break;check(i<4);
 /* A native notification may synchronously reevaluate its binding. */
 void *out=NULL;gcb_get(i,&out,property,bar);if(out)gf_release(out);
}
static void *call(unsigned i,void *bar){void *out=NULL;check(gcb_get(i,&out,(void *)(gf_image+gcb_descriptors[i]),bar)==&out);return out;}
static void balanced(void){for(unsigned i=0;i<used;i++)check(!objects[i].refs);check(*(uint32_t *)(bars[0]+8)==1&&*(uint32_t *)(bars[1]+8)==1);check(gcb_idle());}
static void initialize(void){
 struct {unsigned rva;unsigned char head[16];} code[]={
  {0x39A3AB0,{0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x30,0x49,0x8b,0xf8,0x48,0x8b,0xd9}},
  {0x39A3CA0,{0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30,0x49}},
  {0x39A3E10,{0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x30,0x49,0x8b,0xf8,0x48,0x8b,0xd9}},
  {0x39A4500,{0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x30,0x49,0x8b,0xf8,0x48,0x8b,0xd9}},
  {0x453AF0,{0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0x48}},
  {0x5511C0,{0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40,0x0f}},
  {0x3CC7810,{0x40,0x53,0x48,0x83,0xec,0x30,0x41,0xb8,0xff,0xff,0xff,0xff,0x48,0x8b,0xd9,0xe8}}
 };
 for(unsigned i=0;i<sizeof(code)/sizeof(*code);i++){
  uintptr_t base=(gf_image+code[i].rva)&~UINT64_C(65535);
  if(!VirtualAlloc((void *)base,65536,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE))check(GetLastError()==ERROR_INVALID_ADDRESS);
  memcpy((void *)(gf_image+code[i].rva),code[i].head,16);
 }
 check(VirtualAlloc((void *)(gf_image+0xA9B0000),65536,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
 for(unsigned i=0;i<4;i++){
  uintptr_t *d=(void *)(gf_image+gcb_descriptors[i]);d[0]=gf_image+0x63F8CF8;d[4]=gf_image+gcb_getters[i];d[5]=gf_image+gcb_setters[i];d[7]=gf_image+gcb_labels[i];d[9]=gf_image+0xA9B8EF0;
 }
 for(unsigned i=0;i<2;i++){*(uintptr_t *)bars[i]=gf_image+0x6D3B310;*(uint32_t *)(bars[i]+8)=1;}
}
void entry(void){
 initialize();GarageEntry car={.model=1064,.paint_kind=1,.paint_index=0};car.id[0]=1;
 const char *uri="game:\\media\\fh6mp_bar\\target.webp";
 gcb.deadline=GetTickCount64()+60000;reenter=1;
 check(gcb_tick(1,&car,0,0.2526f,uri)&&gcb.installed==15&&gcb.active&&notifications==4&&strings==1);
 Object *o=call(0,bars[0]);check(o&&o->kind==1&&o->integer==1064);gf_release(o);
 o=call(2,bars[0]);check(o&&o->kind==1&&!o->integer);gf_release(o);
 o=call(3,bars[0]);check(o&&o->kind==2&&o->floating==0.2526f);gf_release(o);
 o=call(1,bars[0]);check(o==gcb.thumbnail&&o->refs==2&&!strcmp(o->text,uri));gf_release(o);
 check(!gdn_q((uintptr_t)bars[0]+0x40)&&!gdn_q((uintptr_t)bars[0]+0x60)&&!gdn_q((uintptr_t)bars[0]+0x68));
 unsigned before=original_calls;check(!call(0,bars[1])&&original_calls==before+1);
 owner=0;check(!call(1,bars[0]));check(!gcb_tick(0,NULL,0,0,NULL)&&gcb.installed==15);owner=1;
 gcb.deadline=GetTickCount64();check(!call(0,bars[0]));gcb.deadline=GetTickCount64()+60000;
 unsigned n=notifications,s=strings;check(gcb_tick(1,&car,0,0.2526f,uri)&&notifications==n&&strings==s);
 car.id[0]=2;check(gcb_tick(1,&car,0,0.2526f,uri)&&notifications==n); /* Exact copy, same visible fields. */
 check(gcb_tick(1,&car,3,0.7f,uri)&&notifications==n+4&&strings==s);
 void *old_string=gcb.thumbnail;car.model=342;
 check(gcb_tick(1,&car,4,0.8f,"game:\\media\\fh6mp_bar\\yellow.webp")&&strings==s+1);
 check(!((Object *)old_string)->refs);
 located=bars[1];n=notifications;check(gcb_tick(1,&car,4,0.8f,gcb.uri)&&notifications==n+8);
 check(*(uint32_t *)(bars[0]+8)==1&&*(uint32_t *)(bars[1]+8)==2);
 check(gcb_tick(0,NULL,0,0,NULL));balanced();
 for(unsigned i=0;i<4;i++)check(gdn_q(gf_image+gcb_descriptors[i]+0x20)==gf_image+gcb_getters[i]);
 /* Validation and string/lookup failures cannot leave getter hooks installed. */
 located=bars[0];string_fail=1;check(!gcb_tick(1,&car,4,0.8f,uri)&&gcb.error==4);string_fail=0;balanced();
 lookup_failed=1;check(!gcb_tick(1,&car,4,0.8f,uri)&&gcb.error==3);lookup_failed=0;balanced();
 check(!gcb_tick(1,&car,33,0.8f,uri)&&gcb.error==1);balanced();
 check(!gcb_tick(1,&car,4,1.1f,uri)&&gcb.error==1);balanced();
 check(gcb_tick(1,&car,4,0.8f,uri));check(gcb_tick(1,NULL,0,0,NULL));balanced();
 check(gcb_tick(1,&car,4,0.8f,uri));
 /* A conflicting slot is never overwritten; recovery pins remain until the
  * original owner restores our slot, blocking unsafe module unload. */
 *(uintptr_t *)(gf_image+gcb_descriptors[0]+0x20)=0x12345678;
 check(!gcb_tick(0,NULL,0,0,NULL)&&!gcb_idle()&&gcb.installed==1&&!gcb.active);
 check(gdn_q(gf_image+gcb_descriptors[0]+0x20)==0x12345678);
 *(uintptr_t *)(gf_image+gcb_descriptors[0]+0x20)=gcb_hook(0);
 check(gcb_tick(0,NULL,0,0,NULL));balanced();
 check(boxes>0);
 printf("car bar: exact receiver, native UInt/Float/String ownership, TTL fallback, change notifications, bar replacement, reentry and conflict-safe restoration PASS\n");fflush(NULL);ExitProcess(0);
}
