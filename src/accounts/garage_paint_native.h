#pragma once
/* Factory paint on a PRIVATE loaded stock resource. Include after gdn_read/q.
 * Caller already owns the native GDN update context and descriptor lifetime.
 * Never serialize/reload after applying: use the independent loaded resource. */
#ifndef GARAGE_PAINT_ADDRESS
#define GARAGE_PAINT_ADDRESS(rva) GARAGE_FILTER_ADDRESS(rva)
#endif
#ifndef GARAGE_PAINT_RESOURCE_PRIORITY
#define GARAGE_PAINT_RESOURCE_PRIORITY 4
#endif
#ifndef GARAGE_PAINT_GUARD
#define GARAGE_PAINT_GUARD() gpn_guard()
#endif
enum { GPN_MAX_MATERIALS=256 };
typedef struct {
    uintptr_t resource,livery,map,begin,end;
    uint32_t count,enabled;
    uintptr_t colour[GPN_MAX_MATERIALS];
    uint64_t id[GPN_MAX_MATERIALS];
    int32_t index[GPN_MAX_MATERIALS];
} GaragePaintMap;
typedef struct {
    GaragePaintMap source,copy,after;
    uint64_t ids[GPN_MAX_MATERIALS];
} GaragePaintWorkspace;
static uint32_t gpn_u(uintptr_t at)
{ uint32_t value=0;gdn_read(at,&value,4);return value; }
static int gpn_guard(void)
{
    static const struct { uintptr_t rva;unsigned char bytes[16]; } contracts[]={
        {0x4910FE0,{0x48,0x89,0x5c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x33,0xff,0x48,0x8b,0xd9,0x48}},
        {0x89B850,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x4c,0x24,0x8,0x57}},
        {0x4913C90,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x54,0x24,0x10,0x55,0x56,0x57,0x41,0x54,0x41}},
        {0x89EEB0,{0x48,0x89,0x5c,0x24,0x8,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x41}},
        {0x4472F0,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x51,0x18,0x48,0x8b,0xd9,0x48,0x83,0xfa}},
        {0x299CDF0,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x8,0x48,0x89,0x68,0x10,0x48,0x89,0x70,0x20,0x57}},
        {0x49CE5E0,{0x48,0x89,0x54,0x24,0x10,0x48,0x89,0x4c,0x24,0x8,0x55,0x53,0x56,0x57,0x41,0x54}},
        {0x4189F0,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x51,0x18,0x48,0x8b,0xd9,0x48,0x83,0xfa}},
        {0x9D6CA0,{0x40,0x57,0x41,0x56,0x48,0x83,0xec,0x38,0x48,0x8b,0x39,0x4c,0x8b,0xf1,0x48,0x85}},
        {0x49366D0,{0x4c,0x8b,0xdc,0x49,0x89,0x5b,0x10,0x49,0x89,0x6b,0x18,0x49,0x89,0x73,0x20,0x57}},
        {0x2A46A90,{0xb8,0x1,0x0,0x0,0x0,0xf0,0xf,0xc1,0x41,0x30,0xff,0xc0,0xc3,0xcc,0xcc,0xcc}},
        {0x33219C0,{0x48,0x89,0x5c,0x24,0x8,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xbb,0xff,0xff}}
    };
    unsigned char bytes[16];
    for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++)
        if(!gdn_read(gf_image+contracts[i].rva,bytes,16) || memcmp(bytes,contracts[i].bytes,16))return 0;
    return gdn_q(gf_image+0x6F91918+0x10)==gf_image+0x2A46A90 &&
           gdn_q(gf_image+0x6F91918+0x18)==gf_image+0x33219C0;
}
static int gpn_map(uintptr_t resource,uint32_t model,GaragePaintMap *out)
{
    memset(out,0,sizeof(*out));out->resource=resource;
    if(!resource || gdn_q(resource)!=gf_image+0x6F91918 || gpn_u(resource+0x8C)!=model ||
       gdn_q(resource+0xD0)!=gf_image+0x6F91E00)return 0;
    out->livery=gdn_q(resource+0x120);
    if(!out->livery || gdn_q(out->livery)!=gf_image+0x6F92058)return 0;
    out->map=gdn_q(out->livery+0xA0);if(!out->map)return 0;
    out->begin=gdn_q(out->map+0x10);out->end=gdn_q(out->map+0x18);
    if(!out->begin || out->end<out->begin || (out->end-out->begin)%24 ||
       (out->end-out->begin)/24>GPN_MAX_MATERIALS)return 0;
    out->count=(uint32_t)((out->end-out->begin)/24);if(!out->count)return 0;
    for(unsigned i=0;i<out->count;i++) {
        out->colour[i]=gdn_q(out->begin+24*i+8);out->id[i]=gdn_q(out->begin+24*i+16);
        if(!out->colour[i] || gdn_q(out->colour[i])!=gf_image+0x6F91E18 ||
           !gdn_read(out->colour[i]+0x1C,&out->index[i],4) || out->index[i]<-1)return 0;
        if(out->index[i]>=0)++out->enabled;
    }
    return out->enabled!=0;
}
static void gpn_destroy_colour(void *ref)
{
    ((void(*)(void *))(GARAGE_PAINT_ADDRESS(0x4472F0)))((char *)ref+0x10);
    uintptr_t resource=gdn_q((uintptr_t)ref+8);
    if(resource)((void(*)(void *))gdn_q(gdn_q(resource)+0x18))((void *)resource);
}
static int gpn_independent(const GaragePaintMap *source,const GaragePaintMap *copy)
{
    if(source->resource==copy->resource || source->livery==copy->livery || source->map==copy->map ||
       source->begin==copy->begin || source->count!=copy->count || source->enabled!=copy->enabled)return 0;
    for(unsigned i=0;i<source->count;i++) {
        if(source->id[i]!=copy->id[i] || source->index[i]!=copy->index[i])return 0;
        for(unsigned j=0;j<source->count;j++)if(source->colour[j]==copy->colour[i])return 0;
    }
    return 1;
}
static int gpn_apply_with_priority(void *descriptor,uint32_t model,uint32_t kind,uint32_t index,uint32_t priority)
{
    if(kind==0)return index==0;
    if((priority!=1 && priority!=4) || kind!=1 || !descriptor || !model || model>1000000 || gpn_u((uintptr_t)descriptor)!=model || !GARAGE_PAINT_GUARD() ||
       gpn_u(gf_image+0xA96EEAC)!=GetCurrentThreadId())return 0;
    GaragePaintWorkspace *w=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*w));if(!w)return 0;
    _Alignas(16) unsigned char path[0x20]={0},saved[0x50],clone[0x50],temp[0x50];
    uintptr_t palette[3]={0};int path_live=0,palette_live=0,saved_live=0,clone_live=0,ok=0;
    uintptr_t ref=(uintptr_t)descriptor+0x290,source=gdn_q(ref+8);
    if(!gpn_map(source,model,&w->source))goto cleanup;
    ((void *(*)(void *,const void *))(GARAGE_PAINT_ADDRESS(0x89B850)))(saved,(void *)ref);saved_live=1;
    if(gdn_q((uintptr_t)saved+8)!=source)goto cleanup;
    ((void *(*)(void *,uint32_t))(GARAGE_PAINT_ADDRESS(0x299CDF0)))(path,model);path_live=1;
    uint64_t length=gdn_q((uintptr_t)path+0x10),capacity=gdn_q((uintptr_t)path+0x18);
    if(!length || length>2048 || capacity<length || capacity>1048576)goto cleanup;
    ((void(*)(void *,const void *))(GARAGE_PAINT_ADDRESS(0x49CE5E0)))(palette,path);palette_live=1;
    if(!palette[0] || palette[1]<palette[0] || palette[2]<palette[1] ||
       (palette[1]-palette[0])%0x50 || (palette[2]-palette[0])>UINT64_C(65536)*0x50)goto cleanup;
    uint64_t count=(palette[1]-palette[0])/0x50;
    if(!count || count>65536 || index>=count)goto cleanup;
    for(unsigned i=0;i<w->source.count;i++)if(w->source.index[i]>=0 && (uint32_t)w->source.index[i]>=count)goto cleanup;
    ((void *(*)(void *))(GARAGE_PAINT_ADDRESS(0x4910FE0)))(clone);clone_live=1;
    ((void *(*)(void *,const void *))(GARAGE_PAINT_ADDRESS(0x89B850)))(temp,saved);
    ((void(*)(void *,void *,int))(GARAGE_PAINT_ADDRESS(0x4913C90)))(clone,temp,(int)priority); /* consumes temp */
    uintptr_t cloned=gdn_q((uintptr_t)clone+8);
    if(!gpn_map(cloned,model,&w->copy) || gpn_u(cloned+0x88)!=priority || !gpn_independent(&w->source,&w->copy))goto cleanup;
    unsigned enabled=0;for(unsigned i=0;i<w->copy.count;i++)if(w->copy.index[i]>=0)w->ids[enabled++]=w->copy.id[i];
    uintptr_t ids[3]={(uintptr_t)w->ids,(uintptr_t)(w->ids+enabled),(uintptr_t)(w->ids+enabled)};
    ((void(*)(void *,const void *,uint32_t,const void *))(GARAGE_PAINT_ADDRESS(0x49366D0)))((void *)w->copy.livery,ids,index,palette);
    if(!gpn_map(cloned,model,&w->after) || w->after.count!=w->copy.count || w->after.enabled!=enabled)goto cleanup;
    for(unsigned i=0;i<w->after.count;i++)
        if(w->after.colour[i]!=w->copy.colour[i] || w->after.id[i]!=w->copy.id[i] ||
           w->after.index[i]!=(w->copy.index[i]>=0 ? (int32_t)index:-1))goto cleanup;
    if(!gpn_map(source,model,&w->after) || memcmp(&w->source,&w->after,sizeof(w->source)))goto cleanup;
    ((void *(*)(void *,const void *))(GARAGE_PAINT_ADDRESS(0x89EEB0)))((void *)ref,clone);
    ok=gdn_q(ref+8)==cloned && gpn_map(cloned,model,&w->after) &&
       w->after.count==w->copy.count && w->after.enabled==enabled;
    if(ok)for(unsigned i=0;i<w->after.count;i++)
        if(w->after.colour[i]!=w->copy.colour[i] || w->after.id[i]!=w->copy.id[i] ||
           w->after.index[i]!=(w->copy.index[i]>=0 ? (int32_t)index:-1)) { ok=0;break; }
cleanup:
    if(clone_live)gpn_destroy_colour(clone);
    if(saved_live)gpn_destroy_colour(saved);
    if(palette_live)((void(*)(void *))(GARAGE_PAINT_ADDRESS(0x9D6CA0)))(palette);
    if(path_live)((void(*)(void *))(GARAGE_PAINT_ADDRESS(0x4189F0)))(path);
    HeapFree(GetProcessHeap(),0,w);return ok;
}
static int gpn_apply(void *descriptor,uint32_t model,uint32_t kind,uint32_t index)
{ return gpn_apply_with_priority(descriptor,model,kind,index,GARAGE_PAINT_RESOURCE_PRIORITY); }
