#pragma once
#include "accounts/garage_row_type_native.h"
/* Per-record image strings. The source SQL table and other copies remain
 * native. Install only on retained projected rows, and restore before their
 * projection/source pins are released. Include after native row API. */
enum { GTI_METHODS=42,GTI_URI_BYTES=512 };
typedef struct {
    void *row;
    GarageEntry car;
    char uri[GTI_URI_BYTES];
} GarageThumbnailBinding;
static struct {
    void *page;
    unsigned count;
    volatile LONG inflight;
    uintptr_t table[1+GTI_METHODS];
    GarageThumbnailBinding rows[GARAGE_LIMIT];
} *gti;
static void *gti_string(void *,void *,const char *);
static void *gti_wstring(void *,void *,const char *);
static int gti_read(uintptr_t at,void *out,SIZE_T bytes)
{
    SIZE_T got=0;
    return at>=0x10000 && at<UINT64_C(0x800000000000) && bytes<=4096 &&
        ReadProcessMemory(GetCurrentProcess(),(void *)at,out,bytes,&got) && got==bytes;
}
static int gti_guard(void)
{
    static const struct { uintptr_t rva;unsigned char bytes[16]; } contracts[]={
        {0x30B5AD0,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48}},
        {0x30B73B0,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48}},
        {0x351F5F0,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x48}},
        {0x429840,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x57,0x48,0x83}}
    };
    unsigned char bytes[16];
    for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++)
        if(!gti_read(gf_image+contracts[i].rva,bytes,16) || memcmp(bytes,contracts[i].bytes,16))return 0;
    uintptr_t table[GTI_METHODS+2];
    if(!gti_read(gf_image+0x6E25240,table,sizeof(table)) ||
       table[1+0xB8/8]!=gf_image+0x30B5AD0 || table[1+0xC0/8]!=gf_image+0x30B73B0 ||
       table[1+0x148/8]!=gf_image+0x4122EE0 || table[1+GTI_METHODS]!=gf_image+0x83812B0)return 0;
    for(unsigned i=1;i<=GTI_METHODS;i++)
        if(table[i]<gf_image || table[i]>=gf_image+0xB3C0000)return 0;
    return 1;
}
static GarageThumbnailBinding *gti_find(void *row)
{
    if(gti)for(unsigned i=0;i<gti->count;i++)if(gti->rows[i].row==row)return &gti->rows[i];
    return NULL;
}
static int gti_row(void *row)
{
    return gti && row && *(uintptr_t *)row==(uintptr_t)(gti->table+1) && gti_find(row)!=NULL;
}
static const char *gti_uri(void *row,const char *key)
{
    if(!key || (strcmp(key,"BigThumbnail") && strcmp(key,"SmallThumbnail")))return NULL;
    GarageThumbnailBinding *binding=gti_find(row);
    return binding && binding->uri[0] ? binding->uri:NULL;
}
static void *gti_string(void *row,void *out,const char *key)
{
    InterlockedIncrement(&gti->inflight);
    const char *uri=gti_uri(row,key);void *result;
#ifdef GARAGE_THUMBNAIL_BIND_OBSERVE
    GARAGE_THUMBNAIL_BIND_OBSERVE(row,key,0,uri!=NULL);
#endif
    if(uri) {
        memset(out,0,32);*(uint64_t *)((char *)out+24)=15;
        result=((void *(*)(void *,const char *,uint64_t))(GARAGE_FILTER_ADDRESS(0x429840)))(out,uri,strlen(uri));
    } else result=((void *(*)(void *,void *,const char *))(GARAGE_FILTER_ADDRESS(0x30B5AD0)))(row,out,key);
    InterlockedDecrement(&gti->inflight);return result;
}
static void *gti_wstring(void *row,void *out,const char *key)
{
    InterlockedIncrement(&gti->inflight);
    const char *uri=gti_uri(row,key);
#ifdef GARAGE_THUMBNAIL_BIND_OBSERVE
    GARAGE_THUMBNAIL_BIND_OBSERVE(row,key,1,uri!=NULL);
#endif
    void *result=uri ? ((void *(*)(void *,const char *))(GARAGE_FILTER_ADDRESS(0x351F5F0)))(out,uri):
        ((void *(*)(void *,void *,const char *))(GARAGE_FILTER_ADDRESS(0x30B73B0)))(row,out,key);
    InterlockedDecrement(&gti->inflight);return result;
}
static int gti_bind(void *page,void *row,const GarageEntry *car,const char *uri)
{
    if(!gf_context() || !gf_page_valid(page) || !row || !car || !car->paint_kind ||
       !auth_nonzero(car->id,16) || !uri || !uri[0] || strlen(uri)>=GTI_URI_BYTES)return 0;
    if(gti && gti->page && gti->page!=page)return 0;
    GarageThumbnailBinding *existing=gti_find(row);
    if(existing)return !memcmp(&existing->car,car,sizeof(*car)) && !strcmp(existing->uri,uri);
    uint32_t model=0;
    if(*(uintptr_t *)row!=gf_image+0x6E25248 || !gf_model(row,&model) || model!=car->model || !gti_guard())return 0;
    if(!gti) {
        gti=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*gti));if(!gti)return 0;
        if(!gti_read(gf_image+0x6E25240,gti->table,sizeof(gti->table))) {
            HeapFree(GetProcessHeap(),0,gti);gti=NULL;return 0;
        }
        gti->table[1+0xB8/8]=(uintptr_t)gti_string;gti->table[1+0xC0/8]=(uintptr_t)gti_wstring;
    }
    if(!gti->page) { gti->page=page;gf_retain(page);gf_row_extension=gti_row; }
    if(gti->count==GARAGE_LIMIT || gti->inflight)return 0;
    GarageThumbnailBinding *binding=&gti->rows[gti->count];
    binding->row=row;binding->car=*car;memcpy(binding->uri,uri,strlen(uri)+1);gf_retain(row);
    MemoryBarrier();++gti->count;
    if(InterlockedCompareExchangePointer((void *volatile *)row,gti->table+1,(void *)(gf_image+0x6E25248))!=(void *)(gf_image+0x6E25248)) {
        --gti->count;memset(binding,0,sizeof(*binding));gf_release(row);return 0;
    }
    return 1;
}
/* The rows remain pinned until every private vptr is restored. A busy callback
 * postpones cleanup; no row/source is freed through a live private table. */
static int gti_restore(void *page)
{
    if(!gti || !gti->page || (page && page!=gti->page))return 1;
    if(!gf_context() || gti->inflight)return 0;
    for(unsigned i=0;i<gti->count;i++) {
        void *row=gti->rows[i].row;
        void *before=InterlockedCompareExchangePointer((void *volatile *)row,
            (void *)(gf_image+0x6E25248),gti->table+1);
        if(before!=gti->table+1 && before!=(void *)(gf_image+0x6E25248))return 0;
    }
    if(gti->inflight)return 0;
    gf_row_extension=NULL;
    for(unsigned i=0;i<gti->count;i++)gf_release(gti->rows[i].row);
    gf_release(gti->page);gti->page=NULL;gti->count=0;
    /* Keep the small bounded table/registry mapped for this pinned DLL's
     * lifetime. A getter that already fetched the old vptr can still enter and
     * safely delegate to the original getter after restoration. */
    return 1;
}
