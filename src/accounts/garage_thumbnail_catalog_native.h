#pragma once
/* Each completed image receives a private native query source. Pending or
 * failed image work uses a normal catalogue row; ownership never disappears. */
#include <stdio.h>
#include "tools/native/garage_thumbnail_cells_native.h"
#define GPM_FAST_VERIFY 1
#include "tools/native/thumbnail_private_mount.h"
typedef struct {
    uint32_t model,index,ready,failed;
    void *source,*witness;
    uint64_t started,query_started_us;
    char uri[256];
} GarageThumbnailSource;
static struct GarageThumbnailCatalog {
    void *page;
    unsigned ready,failed,retiring,count,changed;
    uintptr_t manager_pin;
    ThumbnailPrivateMount mount;
    GarageThumbnailSource entries[GARAGE_LIMIT];
    uint32_t order[GARAGE_LIMIT];
    GarageThumbnailCellEvidence evidence;
} *gct;
static struct { uint32_t mount_us,query_submit_us,query_ready_us,prepare_us; } gct_perf;
static uint64_t gct_key(uint32_t model,uint32_t index)
{ return (uint64_t)model<<32|index; }
/* Detached immutable query sources own no page, command, row, or mount. Their
 * native source reference alone keeps the prepared typed image cells alive. */
typedef struct {
    uint32_t model,index;void *source;char uri[256];
} GarageThumbnailCachedSource;
static struct {
    unsigned count;GarageThumbnailCachedSource entries[GARAGE_LIMIT];
} *gct_cache;
static GarageThumbnailCachedSource *gct_cached(uint32_t model,uint32_t index,int create)
{
    if(!gct_cache) {
        if(!create)return NULL;
        gct_cache=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*gct_cache));
        if(!gct_cache)return NULL;
    }
    uint64_t key=gct_key(model,index);unsigned lo=0,hi=gct_cache->count;
    while(lo<hi) {unsigned mid=lo+(hi-lo)/2;GarageThumbnailCachedSource *e=gct_cache->entries+mid;
        if(gct_key(e->model,e->index)<key)lo=mid+1;else hi=mid;}
    if(lo<gct_cache->count && gct_key(gct_cache->entries[lo].model,gct_cache->entries[lo].index)==key)
        return gct_cache->entries+lo;
    if(!create || gct_cache->count==GARAGE_LIMIT)return NULL;
    memmove(gct_cache->entries+lo+1,gct_cache->entries+lo,
            (gct_cache->count-lo)*sizeof(*gct_cache->entries));
    GarageThumbnailCachedSource *e=gct_cache->entries+lo;memset(e,0,sizeof(*e));
    e->model=model;e->index=index;++gct_cache->count;return e;
}
static void gct_cache_clear(void)
{
    if(!gf_context() || !gct_cache)return;
    for(unsigned i=0;i<gct_cache->count;i++)if(gct_cache->entries[i].source)gf_release(gct_cache->entries[i].source);
    HeapFree(GetProcessHeap(),0,gct_cache);gct_cache=NULL;
}
static GarageThumbnailSource *gct_find(uint32_t model,uint32_t index,int create)
{
    if(!gct)return NULL;
    uint64_t key=gct_key(model,index);unsigned lo=0,hi=gct->count;
    while(lo<hi) {unsigned mid=lo+(hi-lo)/2;GarageThumbnailSource *e=gct->entries+gct->order[mid];
        if(gct_key(e->model,e->index)<key)lo=mid+1;else hi=mid;}
    if(lo<gct->count) {GarageThumbnailSource *e=gct->entries+gct->order[lo];
        if(e->model==model && e->index==index)return e;}
    if(!create || gct->count==GARAGE_LIMIT)return NULL;
    unsigned at=gct->count;
    memmove(gct->order+lo+1,gct->order+lo,(gct->count-lo)*sizeof(*gct->order));
    gct->order[lo]=at;++gct->count;
    GarageThumbnailSource *e=gct->entries+at;e->model=model;e->index=index;return e;
}
static int gct_close_mount(void)
{
    if(!gct)return 1;
    if(gct->mount.filesystem) {
        int closed=gpm_close(&gct->mount);
        if(!closed && gct->mount.filesystem)return 0;
    }
    if(gct->manager_pin)gpm_ref(gf_image,gct->manager_pin,0);
    HeapFree(GetProcessHeap(),0,gct);gct=NULL;return 1;
}
static int gct_idle(void) {return gct==NULL;}
static int gct_wanted(const GaragePresentation *view)
{
    for(unsigned i=0;i<view->count;i++)if(view->cars[i].paint_kind==1)return 1;
    return 0;
}
static int gct_presentation_ready(void *page,const GaragePresentation *view)
{
    if(gct && gct->failed)return 1;
    for(unsigned i=0;i<view->count;i++) {
        char uri[256];const GarageEntry *car=view->cars+i;
        if(!gtr_uri(car,uri))continue;
        GarageThumbnailSource *e=gct_find(car->model,car->paint_index,0);
        if(!gct || gct->page!=page || !e || (!e->ready && !e->failed))return 0;
    }
    return 1;
}
static int gct_source(void *page,uint32_t model,void **out)
{
    *out=NULL;
    void *provider=((void *(*)(void *))(GARAGE_FILTER_ADDRESS(0x4D6C910)))(page);
    if(provider!=(char *)page+0x4E0 || *(uintptr_t *)provider!=gf_image+0x64D0F88)return 0;
    void *type=((void *(*)(void))(GARAGE_FILTER_ADDRESS(0x42AA900)))();if(!type)return 0;
    void *memory=((void *(*)(size_t,void *))(GARAGE_FILTER_ADDRESS(0x3C4FA00)))(0x170,type);if(!memory)return 0;
    void *source=((void *(*)(void *))(GARAGE_FILTER_ADDRESS(0x42A33B0)))(memory);
    if(source!=memory || *(uintptr_t *)source!=gf_image+0x6E4A060 || !*(uint32_t *)((char *)source+8))return 0;
    *out=source;char predicate[80];
    int length=snprintf(predicate,sizeof(predicate),"Garage.ModelId=%u",model);
    if(length<=0 || length>=(int)sizeof(predicate))return 0;
    ((void (*)(void *,void *,const char *))(GARAGE_FILTER_ADDRESS(0x42B1730)))(source,provider,predicate);
    return 1;
}
static uintptr_t gct_data(void *source)
{
    uintptr_t data=gdn_q((uintptr_t)source+0xB8);
    if(!data) {
        uintptr_t future=gdn_q((uintptr_t)source+0xC8);
        if(future && gdn_q(future)==gf_image+0x6C95EA8)
            ((unsigned char (*)(void *))(GARAGE_FILTER_ADDRESS(0x4123500)))(source);
        data=gdn_q((uintptr_t)source+0xB8);
    }
    return data && gdn_q(data)==gf_image+0x6C94A30 ? data:0;
}
static uint32_t gct_reference(uint32_t model)
{
    unsigned lo=0,hi=gcf_state->count;
    while(lo<hi) {unsigned mid=lo+(hi-lo)/2;if(gcf_state->index[mid].model<model)lo=mid+1;else hi=mid;}
    return lo<gcf_state->count && gcf_state->index[lo].model==model ? gcf_state->index[lo].index:UINT32_MAX;
}
/* Ready events remain latched until the projection accepts them; an open action
 * popup can postpone image-only refresh without losing the event. */
static int gct_tick(void *page,const GaragePresentation *view)
{
    if(!gf_context())return 0;
    if(gct && gct->retiring && !gct_close_mount())return 0;
    if(!gcf_state || gcf_state->page!=page || !gct_wanted(view))return 0;
    if(!gct) {
        gct=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*gct));if(!gct)return 0;
        gct->page=page;memset(&gct_perf,0,sizeof(gct_perf));
    }
    if(gct->page!=page || gct->failed)return 0;
    unsigned submitted=0;
    for(unsigned i=0;i<view->count;i++) {
        const GarageEntry *car=view->cars+i;char uri[256];
        if(!gtr_uri(car,uri))continue;
        GarageThumbnailSource *e=gct_find(car->model,car->paint_index,0);
        if(!e) {
            if(submitted==2)continue;
            e=gct_find(car->model,car->paint_index,1);if(!e)continue;
        }
        if(e->ready || e->failed)continue;
        if(!e->source) {
            GarageThumbnailCachedSource *cached=gct_cached(car->model,car->paint_index,0);
            int reuse=cached && cached->source && !strcmp(cached->uri,uri) &&
                gdn_q((uintptr_t)cached->source)==gf_image+0x6E4A060 && gct_data(cached->source);
            if(!reuse && submitted==2)continue;
            if(!gct->mount.filesystem) {
                uint64_t started=gf_clock_us();uintptr_t manager=gdn_q(gf_image+0xA8AEF68);
                const char *base=gtr_base();
                if(!base || !gpm_guard(gf_image) || gdn_q(manager)!=gf_image+0x6B9B490) {gct->failed=1;return 0;}
                gpm_ref(gf_image,manager,1);gct->manager_pin=manager;
                if(!gpm_open_base(gf_image,&gct->mount,base)) {gct->failed=1;return 0;}
                gct_perf.mount_us=(uint32_t)(gf_clock_us()-started);
            }
            if(reuse) {
                gf_retain(cached->source);e->source=cached->source;
                memcpy(e->uri,uri,strlen(uri)+1);e->ready=1;gct->ready=1;gct->changed=1;continue;
            }
            ++submitted;
            memcpy(e->uri,uri,strlen(uri)+1);e->started=GetTickCount64();e->query_started_us=gf_clock_us();
            if(!gct_source(page,e->model,&e->source) || !gct_source(page,e->model,&e->witness))e->failed=1;
            gct_perf.query_submit_us+=(uint32_t)(gf_clock_us()-e->query_started_us);
        }
        if(e->failed)continue;
        uintptr_t data=gct_data(e->source),witness=gct_data(e->witness);
        if(!data || !witness) {if(GetTickCount64()-e->started>30000)e->failed=1;continue;}
        gct_perf.query_ready_us=(uint32_t)(gf_clock_us()-e->query_started_us);
        if(!gcf_ready)continue;
        uint32_t reference=gct_reference(e->model);
        GarageThumbnailTableRow rows[3]={{data,0},{(uintptr_t)gcf_state->data,reference},{witness,0}};
        uint64_t started=gf_clock_us();
        if(reference==UINT32_MAX || !gtc_prepare_model(gf_image,rows,e->model,e->uri,&gct->evidence)) {e->failed=1;continue;}
        gct_perf.prepare_us+=(uint32_t)(gf_clock_us()-started);
        gf_release(e->witness);e->witness=NULL;e->ready=1;gct->ready=1;gct->changed=1;
    }
    return gct->changed;
}
static void gct_applied(void *page)
{if(gct && gct->page==page)gct->changed=0;}
static int gct_instance_current(void *row,const GarageEntry *car)
{
    if(!row || *(uintptr_t *)row!=gf_image+0x6E25248 || !gcf_state || !gcf_registered_row(row))return 0;
    GarageThumbnailSource *e=gct_find(car->model,car->paint_index,0);
    void *source=e && e->ready && !e->failed ? e->source:gcf_state->source;
    return *(void **)((char *)row+0x60)==source;
}
static int gct_row(void *page,const GarageEntry *car,void **out)
{
    *out=NULL;GarageThumbnailSource *e=gct_find(car->model,car->paint_index,0);
    if(!gf_context() || !gcf_state || gcf_state->page!=page || !gf_page_valid(page))return 0;
    if(!gct || gct->page!=page || gct->failed || !e || !e->ready || e->failed)
        return gcf_row(page,car->model,out);
    if(gcf_state->rows_count==GCF_ROW_LIMIT)return gcf_row(page,car->model,out);
    gf_retain(e->source);void *row=NULL;
    void **result=((void **(*)(void *,void **,void *,uint32_t))(GARAGE_FILTER_ADDRESS(0x40F15F0)))(e->source,&row,e->source,0);
    uint32_t model=0;
    if(result!=&row || !row || *(uintptr_t *)row!=gf_image+0x6E25248 ||
       *(void **)((char *)row+0x60)!=e->source || *(uint32_t *)((char *)row+0x68) ||
       !gf_model(row,&model) || model!=car->model || !gcf_command(row)) {
        if(row)gf_release(row);gf_release(e->source);return gcf_row(page,car->model,out);
    }
    unsigned at=gcf_state->rows_count++;gcf_state->rows[at].row=row;gcf_state->rows[at].source=e->source;
    gf_retain(row);*out=row;return 1;
}
static void gct_finished(void *page)
{
    if(!gf_context())return;
    int retiring=gct && (!page || gct->page==page);
    if(retiring && !gct->retiring) {
        for(unsigned i=0;i<gct->count;i++) {
            GarageThumbnailSource *source=gct->entries+i;
            if(source->ready && !source->failed && source->source && !source->witness) {
                GarageThumbnailCachedSource *cached=gct_cached(source->model,source->index,1);
                if(cached) {
                    /* Cache gets its own owner before page-state/source pins
                     * are released. Replacing the same source is balanced. */
                    gf_retain(source->source);
                    if(cached->source)gf_release(cached->source);
                    cached->source=source->source;memcpy(cached->uri,source->uri,sizeof(cached->uri));
                }
            }
            if(gct->entries[i].source)gf_release(gct->entries[i].source);
            if(gct->entries[i].witness)gf_release(gct->entries[i].witness);
            gct->entries[i].source=gct->entries[i].witness=NULL;
        }
        gct->retiring=1;gct->ready=0;
    }
    gcf_finished(page);
    if(retiring)gct_close_mount();
}
