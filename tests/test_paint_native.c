/* Isolated post-proof regression fixture: real paint capture/application code,
 * native allocation/resource/paint callees stubbed; never discovers a game. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "native/process_support.h"
#include "accounts/purchase_wire.h"
static uintptr_t gf_image=UINT64_C(0x140000000),image=UINT64_C(0x140000000);
static unsigned guard=1,owner=1;
static uintptr_t address(unsigned);
#define GARAGE_FILTER_ADDRESS(rva) address(rva)
#define GARAGE_PAINT_GUARD() guard
static int gdn_read(uintptr_t at,void *out,SIZE_T bytes) { return read_exact(GetCurrentProcess(),at,out,bytes); }
static uintptr_t gdn_q(uintptr_t at) { uintptr_t v=0;gdn_read(at,&v,8);return v; }
static int native_context(void) { return owner; }
#include "accounts/garage_paint_native.h"
static int capture_read(uintptr_t,void *,SIZE_T);
#define PURCHASE_PAINT_READ(at,value,bytes) capture_read(at,value,bytes)
#include "accounts/purchase_paint_native.h"
#define check(x) do { if(!(x)) { printf("paint fixture failed at %u\n",(unsigned)__LINE__);fflush(NULL);ExitProcess(2); } } while(0)
#define Q(p,o) (*(uintptr_t *)((unsigned char *)(p)+(o)))
#define U(p,o) (*(uint32_t *)((unsigned char *)(p)+(o)))
typedef struct {
 _Alignas(8) unsigned char resource[0x200],livery[0xB0],map[0x20],entries[18*24],colour[18][0x30];
 unsigned refs;
} Resource;
static Resource objects[64];static unsigned used;
static unsigned char descriptor[0x400],other_descriptor[0x400],page[0x600],palette_bytes[5*0x50];
static unsigned unstable,selected_reads;
static unsigned palette_count=4,source_mutation,apply_bad,alias_clone,alias_material;
static unsigned ctor_calls,copy_calls,clone_calls,assign_calls,apply_calls,palette_loads,palette_frees,path_frees,string_frees;
static Resource *original;
static Resource *find(uintptr_t p) { for(unsigned i=0;i<used;i++)if((uintptr_t)objects[i].resource==p)return &objects[i];check(0);return NULL; }
static void retain(uintptr_t p) { ++find(p)->refs; }
static void release(void *p) { Resource *r=find((uintptr_t)p);check(r->refs);--r->refs; }
static Resource *new_resource(int index)
{
 check(used<64);Resource *r=&objects[used++];memset(r,0,sizeof(*r));r->refs=1;
 Q(r->resource,0)=image+0x6F91918;U(r->resource,0x8C)=342;U(r->resource,0x88)=0x7fffffff;
 Q(r->resource,0xD0)=image+0x6F91E00;Q(r->resource,0x120)=(uintptr_t)r->livery;
 Q(r->livery,0)=image+0x6F92058;Q(r->livery,0xA0)=(uintptr_t)r->map;
 Q(r->map,0x10)=(uintptr_t)r->entries;Q(r->map,0x18)=(uintptr_t)(r->entries+sizeof(r->entries));
 for(unsigned i=0;i<18;i++) { Q(r->entries,24*i+8)=(uintptr_t)r->colour[i];Q(r->entries,24*i+16)=100+i;
  Q(r->colour[i],0)=image+0x6F91E18;U(r->colour[i],0x1C)=i<7 ? (uint32_t)index:UINT32_MAX; }
 return r;
}
static void *native_ctor(void *p) { memset(p,0,0x50);++ctor_calls;return p; }
static void *native_copy(void *to,const void *from) { memcpy(to,from,0x50);if(Q(to,8))retain(Q(to,8));++copy_calls;return to; }
static void native_clone(void *to,void *temp,int priority)
{
 ++clone_calls;Resource *source=find(Q(temp,8)),*r=alias_clone ? source:new_resource(0);
 if(alias_clone)retain((uintptr_t)r->resource);
 else for(unsigned i=0;i<18;i++)U(r->colour[i],0x1C)=U(source->colour[i],0x1C);
 if(alias_material)Q(r->entries,8)=Q(source->entries,8);
 U(r->resource,0x88)=(uint32_t)priority;Q(to,8)=(uintptr_t)r->resource;release((void *)Q(temp,8));
}
static void *native_assign(void *to,const void *from) { ++assign_calls;uintptr_t old=Q(to,8);retain(Q(from,8));memcpy(to,from,0x50);release((void *)old);return to; }
static void native_string(void *p) { (void)p;++string_frees; }
static void *native_path(void *p,uint32_t model) { check(model==342);memset(p,0,32);memcpy(p,"FER_F50_95",10);Q(p,16)=10;Q(p,24)=15;return p; }
static void native_path_free(void *p) { (void)p;++path_frees; }
static void native_palette(void *p,const void *name) { (void)name;++palette_loads;uintptr_t *v=p;v[0]=(uintptr_t)palette_bytes;v[1]=v[0]+palette_count*0x50;v[2]=v[1]; }
static void native_palette_free(void *p) { (void)p;++palette_frees; }
static void native_apply(void *livery,const void *opaque,uint32_t index,const void *palette)
{
 (void)palette;++apply_calls;check(index<palette_count);const uintptr_t *ids=opaque;check((ids[1]-ids[0])/8==7);
 Resource *r=NULL;for(unsigned i=0;i<used;i++)if(objects[i].livery==livery)r=&objects[i];check(r!=NULL);
 if(!apply_bad)for(uintptr_t at=ids[0];at<ids[1];at+=8)for(unsigned i=0;i<18;i++)if(*(uint64_t *)at==Q(r->entries,24*i+16))U(r->colour[i],0x1C)=index;
 if(source_mutation)U(original->colour[0],0x1C)=3;
}
static uintptr_t address(unsigned rva)
{
 switch(rva) {
 case 0x4910FE0:return (uintptr_t)native_ctor;case 0x89B850:return (uintptr_t)native_copy;
 case 0x4913C90:return (uintptr_t)native_clone;case 0x89EEB0:return (uintptr_t)native_assign;
 case 0x4472F0:return (uintptr_t)native_string;case 0x299CDF0:return (uintptr_t)native_path;
 case 0x49CE5E0:return (uintptr_t)native_palette;case 0x4189F0:return (uintptr_t)native_path_free;
 case 0x9D6CA0:return (uintptr_t)native_palette_free;case 0x49366D0:return (uintptr_t)native_apply;
 default:check(0);return 0;
 }
}
static void reset(void)
{
 used=0;memset(objects,0,sizeof(objects));memset(descriptor,0,sizeof(descriptor));memset(other_descriptor,0,sizeof(other_descriptor));
 original=new_resource(0);original->refs=2;U(descriptor,0)=U(other_descriptor,0)=342;
 Q(descriptor,0x298)=Q(other_descriptor,0x298)=(uintptr_t)original->resource;
 guard=owner=1;palette_count=4;source_mutation=apply_bad=alias_clone=alias_material=0;
 ctor_calls=copy_calls=clone_calls=assign_calls=apply_calls=palette_loads=palette_frees=path_frees=string_frees=0;
}
static void balanced(void)
{
 check(palette_loads==palette_frees && palette_loads==path_frees);
 unsigned refs=0;for(unsigned i=0;i<used;i++)refs+=objects[i].refs;check(refs==2);
}
static int capture_read(uintptr_t at,void *out,SIZE_T bytes)
{
 if(at==(uintptr_t)page+0x51C && unstable && ++selected_reads==2)U(page,0x51C)=0;
 return read_exact(GetCurrentProcess(),at,out,bytes);
}
static void paint_page(Resource *r,unsigned index)
{
 memset(page,0,sizeof(page));Q(page,0)=image+0x7031328;page[0x3E1]=1;U(page,0x50C)=342;U(page,0x598)=2;U(page,0x51C)=index;Q(page,0x530)=(uintptr_t)r->resource;
}
void entry(void)
{
 check(VirtualAlloc((void *)(image+0xA960000),0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
 check(VirtualAlloc((void *)(image+0x6F90000),0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
 U((void *)(image+0xA960000),0xEEAC)=GetCurrentThreadId();Q((void *)(image+0x6F91918),0x18)=(uintptr_t)release;
 reset();check(gpn_apply(descriptor,342,0,0));check(!gpn_apply(descriptor,342,0,2));check(!clone_calls);
 check(!gpn_apply(descriptor,342,2,0));guard=0;check(!gpn_apply(descriptor,342,1,2));guard=1;
 check(!gpn_apply(descriptor,343,1,2));check(!clone_calls);balanced();
 for(unsigned invalid=4;invalid<7;invalid++) { reset();check(!gpn_apply(descriptor,342,1,invalid));check(!clone_calls);balanced(); }
 reset();palette_count=0;check(!gpn_apply(descriptor,342,1,0));balanced();
 reset();palette_count=65536;check(gpn_apply(descriptor,342,1,65535));balanced();
 reset();palette_count=65536;check(!gpn_apply(descriptor,342,1,65536));check(!clone_calls);balanced();
 reset();palette_count=65537;check(!gpn_apply(descriptor,342,1,0));check(!clone_calls);balanced();
 reset();check(gpn_apply(descriptor,342,1,2));check(assign_calls==1 && apply_calls==1 && clone_calls==1 && ctor_calls==1 && copy_calls==2 && string_frees==2);
 check(Q(descriptor,0x298)!=Q(other_descriptor,0x298));Resource *yellow=find(Q(descriptor,0x298));
 check(yellow->refs==1 && original->refs==1);for(unsigned i=0;i<7;i++)check(U(yellow->colour[i],0x1C)==2 && U(original->colour[i],0x1C)==0);balanced();
 check(gpn_apply(other_descriptor,342,1,0));check(Q(other_descriptor,0x298)!=Q(descriptor,0x298));
 for(unsigned i=0;i<7;i++)check(U(yellow->colour[i],0x1C)==2);balanced();
 for(unsigned scenario=0;scenario<4;scenario++) { reset();alias_clone=scenario==0;alias_material=scenario==1;apply_bad=scenario==2;source_mutation=scenario==3;
  check(!gpn_apply(descriptor,342,1,2));check(!assign_calls);check(Q(descriptor,0x298)==(uintptr_t)original->resource);balanced(); }
 reset();Q(original->map,0x18)=(uintptr_t)original->entries+257*24;check(!gpn_apply(descriptor,342,1,2));check(!clone_calls);balanced();
 reset();for(unsigned i=0;i<18;i++)U(original->colour[i],0x1C)=UINT32_MAX;check(!gpn_apply(descriptor,342,1,2));balanced();
 reset();Resource *capture=new_resource(2);paint_page(capture,2);PurchasePaint out={9,9};check(purchase_paint_capture(page,&out) && out.kind==1 && out.index==2);
 for(unsigned scenario=0;scenario<16;scenario++) {
  paint_page(capture,2);for(unsigned i=0;i<18;i++) { U(capture->colour[i],0x1C)=i<7 ? 2:UINT32_MAX;U(capture->colour[i],0x14)=U(capture->colour[i],0x18)=0;Q(capture->colour[i],0x20)=0; }
  owner=1;unstable=selected_reads=0;Q(capture->resource,0xD0)=image+0x6F91E00;Q(capture->livery,0)=image+0x6F92058;Q(capture->colour[0],0)=image+0x6F91E18;U(capture->resource,0x8C)=342;Q(capture->map,0x18)=(uintptr_t)(capture->entries+sizeof(capture->entries));
  switch(scenario) { case 0:owner=0;break;case 1:page[0x3E1]=0;break;case 2:U(page,0x598)=1;break;case 3:U(capture->resource,0x8C)=343;break;
   case 4:U(page,0x51C)=65536;break;case 5:U(capture->colour[0],0x1C)=0;break;case 6:Q(capture->colour[0],0x20)=1;break;
   case 7:U(capture->colour[0],0x14)=1;break;case 8:for(unsigned i=0;i<18;i++)U(capture->colour[i],0x1C)=UINT32_MAX;break;
   case 9:Q(capture->map,0x18)=(uintptr_t)capture->entries+257*24;break;case 10:U(capture->colour[0],0x1C)=UINT32_MAX-1;break;
   case 11:Q(page,0)=0;break;case 12:Q(capture->resource,0xD0)=0;break;case 13:Q(capture->livery,0)=0;break;
   case 14:Q(capture->colour[0],0)=0;break;case 15:unstable=1;break; }
  out=(PurchasePaint){9,9};check(!purchase_paint_capture(page,&out) && !out.kind && !out.index);
 }
 owner=1;unstable=0;paint_page(capture,0);for(unsigned i=0;i<18;i++)U(capture->colour[i],0x1C)=i<7 ? 0:UINT32_MAX;Q(capture->map,0x18)=(uintptr_t)(capture->entries+sizeof(capture->entries));
 check(purchase_paint_capture(page,&out) && out.kind==1 && out.index==0);
 paint_page(capture,65535);for(unsigned i=0;i<7;i++)U(capture->colour[i],0x1C)=65535;
 check(purchase_paint_capture(page,&out) && out.kind==1 && out.index==65535);
 /* Live black purchase exposed uninitialized +24 bytes beside the native
  * DWORD special field. Both consent-time and confirm-time reads must accept
  * factory3 without treating those adjacent bytes as a special paint ID. */
 paint_page(capture,3);for(unsigned i=0;i<18;i++) {
  U(capture->colour[i],0x1C)=i<7 ? 3:UINT32_MAX;
  U(capture->colour[i],0x20)=0;U(capture->colour[i],0x24)=i%2 ? UINT32_MAX:0x45485720;
 }
 PurchasePaint consent_paint={0};
 check(purchase_paint_capture(page,&consent_paint) && consent_paint.kind==1 && consent_paint.index==3);
 for(unsigned i=0;i<18;i++)U(capture->colour[i],0x24)^=0x9e3779b9;
 check(purchase_paint_capture(page,&out) && out.kind==consent_paint.kind && out.index==consent_paint.index);
 for(unsigned i=0;i<7;i++) {
  U(capture->colour[i],0x20)=0x80000000;
  out=(PurchasePaint){9,9};check(!purchase_paint_capture(page,&out) && !out.kind && !out.index);
  U(capture->colour[i],0x20)=0;
 }
 U(capture->colour[0],0x1C)=2;
 check(!purchase_paint_capture(page,&out));U(capture->colour[0],0x1C)=3;
 unstable=1;selected_reads=0;check(!purchase_paint_capture(page,&out));unstable=0;
 puts("native paint: bounds, exact capture, independent per-copy loaded resources, source immutability, retained assignment and failure cleanup PASS");fflush(NULL);ExitProcess(0);
}
