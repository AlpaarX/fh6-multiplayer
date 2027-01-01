#pragma once
/* Exact-build diagnostic helper: native painted-car thumbnail to memory only.
 * Caller owns known-image validation and invokes ALL functions on the game's
 * owner queue. No CGarage, native ownership query/update, UI input, or save API.
 * Memory-output Yellow F50 and native WebP image loading are live-proven.
 *
 * Native caller9ADA63 proves request ABI; argument5=1 selects MEMORY output.
 * Encoder8B0D40 branches on job+88:1 ->2BBF7E0 memory stream;0 ->storage write.
 * Never expose this argument to callers. Last1 is the Big-thumbnail mask.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct {
    SRWLOCK lock;void *resource;
    uint32_t owner,started;
} GarageThumbnailMemory;
_Static_assert(offsetof(GarageThumbnailMemory,resource)==8,"Native resource reference ABI");
static int gtm_read(uintptr_t p,void *out,SIZE_T n)
{ SIZE_T got=0;return p>=0x10000 && ReadProcessMemory(GetCurrentProcess(),(void *)p,out,n,&got) && got==n; }
static uintptr_t gtm_q(uintptr_t p)
{ uintptr_t q=0;gtm_read(p,&q,8);return q; }
static uint32_t gtm_u(uintptr_t p)
{ uint32_t u=0;gtm_read(p,&u,4);return u; }
static int gtm_owner(uintptr_t image)
{ return gtm_u(image+0xA96EEAC)==GetCurrentThreadId(); }
static int gtm_guard(uintptr_t image)
{
    static const struct { uintptr_t rva;unsigned char bytes[16]; } c[]={
{0x89b850, {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x4c,0x24,0x8,0x57}},
{0x8ad4b0, {0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x20,0x4c}},
{0x8ad290, {0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x4c}},
{0x8a2ff0, {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x55}},
{0x8a9ae0, {0x48,0x8b,0x51,0x8,0x48,0x85,0xd2,0x74,0x24,0xf,0xb6,0x42,0x34,0x3c,0x4,0x75}},
{0x8a7ac0, {0x48,0x89,0x5c,0x24,0x8,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0x41,0x10,0x48,0x8b}},
{0x8b0d40, {0x48,0x89,0x5c,0x24,0x8,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x8b,0xec,0x48}}
    };
    unsigned char bytes[16];for(unsigned i=0;i<sizeof(c)/sizeof(c[0]);i++)
        if(!gtm_read(image+c[i].rva,bytes,sizeof(bytes)) || memcmp(bytes,c[i].bytes,sizeof(bytes)))return 0;
    return gtm_q(image+0x649C288+0xD8)==image+0x8A9BC0 &&
        gtm_q(image+0x649C288+0xE0)==image+0x8B21D0;
}
static int gtm_paint_valid(uintptr_t image,uintptr_t resource,uint32_t model,uint32_t index,
                           unsigned expected_count,unsigned expected_enabled)
{
    if(!model || model>1000000 || index>65535 || gtm_q(resource)!=image+0x6F91918 ||
       gtm_u(resource+0x8C)!=model || gtm_u(resource+0x88)!=1 ||
       gtm_q(resource+0xD0)!=image+0x6F91E00)return 0;
    uintptr_t livery=gtm_q(resource+0x120);
    if(gtm_q(livery)!=image+0x6F92058)return 0;
    uintptr_t map=gtm_q(livery+0xA0),begin=gtm_q(map+0x10),end=gtm_q(map+0x18);
    if(!begin || end<=begin || (end-begin)%24 || (end-begin)/24>256)return 0;
    unsigned count=(unsigned)((end-begin)/24),enabled=0;
    if(expected_count && count!=expected_count)return 0;
    for(unsigned i=0;i<count;i++) {
        uintptr_t colour=gtm_q(begin+i*24+8);
        if(gtm_q(colour)!=image+0x6F91E18)return 0;
        int32_t actual=(int32_t)gtm_u(colour+0x1C);
        if(actual < -1)return 0;
        if(actual>=0) {if((uint32_t)actual!=index)return 0;++enabled;}
    }
    return enabled && (!expected_enabled || enabled==expected_enabled);
}
/* Independent prepared description, requested manufacturer paint already applied.
 * Validation reads only; native request copies parts and its ColourData input.
 * CopyColourRef creates a consumed temporary: do not destroy temp afterward.
 */
static int gtm_start_paint(uintptr_t image,GarageThumbnailMemory *request,const void *description,
                           uint32_t model,uint32_t index)
{
    if(!request || request->started || request->resource || !gtm_owner(image) || !gtm_guard(image))return 0;
    uintptr_t d=(uintptr_t)description,r=gtm_q(d+0x298);
    unsigned char manager_enabled=0;uintptr_t manager=gtm_q(image+0xA7D9E28);
    if(gtm_u(d)!=model || !gtm_paint_valid(image,r,model,index,0,0) || !manager ||
       !gtm_read(manager+0xE8,&manager_enabled,1) || !manager_enabled)return 0;
    unsigned char snapshot[0x50];if(!gtm_read(d+0x290,snapshot,sizeof(snapshot)))return 0;
    _Alignas(16) unsigned char temp[0x50];InitializeSRWLock(&request->lock);
    request->owner=GetCurrentThreadId();
    ((void *(*)(void *,const void *))(image+0x89B850))(temp,(void *)(d+0x290));
    ((void(*)(void *,uint32_t,void *,const void *,int,int))(image+0x8AD4B0))
        (request,model,temp,(void *)(d+0xC),1,1);
    request->started=1;
    unsigned char after[0x50];
    uintptr_t rendered=gtm_q((uintptr_t)request->resource+0x80);
    return request->resource && gtm_q((uintptr_t)request->resource)==image+0x649C288 &&
        rendered && gtm_u(rendered+0x8C)==model && gtm_q(rendered+0xA0)==r &&
        gtm_paint_valid(image,r,model,index,0,0) &&
        gtm_read(d+0x290,after,sizeof(after)) && !memcmp(snapshot,after,sizeof(after));
}
/* Compatibility diagnostic keeps its original exact F50/Yellow contract. */
static int gtm_start(uintptr_t image,GarageThumbnailMemory *request,const void *description)
{
    if(!gtm_paint_valid(image,gtm_q((uintptr_t)description+0x298),342,2,18,7))return 0;
    return gtm_start_paint(image,request,description,342,2);
}
/* Pending0; ready1; invalid/error-1. Copies an image only when native render job
 * reached13, selected memory output1, and a complete memory stream is retained.
 * Output image format must be inspected before choosing a filename/decoder.
 */
static int gtm_copy_image(uintptr_t image,GarageThumbnailMemory *request,void *out,size_t capacity,size_t *written)
{
    *written=0;if(!request || !request->started || request->owner!=GetCurrentThreadId() || !gtm_owner(image))return -1;
    uintptr_t r=(uintptr_t)request->resource;if(!r || gtm_q(r)!=image+0x649C288)return -1;
    if(!((unsigned char(*)(void *))(image+0x8A9AE0))(request))return 0;
    uintptr_t job=gtm_q(r+0x268),b=gtm_q(job+0x10),e=gtm_q(job+0x18);
    if(gtm_q(job)!=image+0x649C150 || gtm_u(job+8)!=13 || gtm_u(job+0x88)!=1 ||
       !b || e-b!=8 || gtm_u(gtm_q(b))!=0)return -1;
    void *stream=NULL;((void **(*)(void *,void **,uint32_t))(image+0x8A7AC0))((void *)job,&stream,0);
    if(!stream)return -1;
    uintptr_t p=(uintptr_t)stream,buffer=gtm_q(p+0x30);uint64_t length=gtm_q(p+0x38);
    int ok=gtm_q(p)==image+0x6BC9108 && buffer && length>=16 && length<=2*1024*1024 &&
        length<=capacity && gtm_read(buffer,out,(size_t)length);
    ((void(*)(void *))gtm_q(gtm_q(p)+0x18))(stream);
    if(ok)*written=(size_t)length;return ok ? 1:-1;
}
/* Releasing the caller pin does not cancel the manager's retained queue entry.
 * Prefer release after ready/error completion. The native manager owns its job.
 */
static int gtm_release(uintptr_t image,GarageThumbnailMemory *request)
{
    if(!request || !gtm_owner(image) || (request->started && request->owner!=GetCurrentThreadId()))return 0;
    void *r=request->resource;request->resource=NULL;request->started=0;
    if(r)((void(*)(void *))gtm_q(gtm_q((uintptr_t)r)+0x18))(r);return 1;
}
