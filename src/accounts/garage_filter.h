#pragma once
/* UI-only presentation transaction. Server instance IDs map to retained native
 * display rows; neither native save assets nor server ownership is changed. */
#include "accounts/garage_presentation.h"
typedef struct {
    int (*context)(void);
    int (*page_valid)(void *);
    void (*retain)(void *);void (*release)(void *);
    int (*collection)(void *,void **);int (*selection)(void *,void **);
    int (*create)(void **);int (*count)(void *,uint32_t *);
    int (*get)(void *,uint32_t,void **);int (*model)(void *,uint32_t *);
    int (*append)(void *,void *);
    int (*assign)(void *,void *);int (*select)(void *,void *);
    int (*groups)(void *);
    /* Preserve the first page backup and add previously unseen rows on refresh. */
    int (*capture)(void *,void **,uint32_t);
    int (*restore)(void *,void *,void *);
    void (*finished)(void *);
    /* Optional extra-copy presentation factory. The retained original page and
     * collection must outlive the returned, independently retained row. */
    int (*clone)(void *page,void *template_row,void **out);
    /* Optional genuine catalogue facade for a model absent from the original
     * garage. The adapter pins its backing source until finished(). */
    int (*create_model)(void *page,uint32_t model,void **out);
    /* Optional per-instance appearance source. Painted records use this
     * factory so their image data never changes a native/shared source. */
    int (*create_instance)(void *page,const GarageEntry *car,void **out);
    /* Borrowed row/entry; return zero when a painted fallback needs replacing.
     * A NULL callback preserves the ordinary exact-instance reuse policy. */
    int (*instance_current)(void *row,const GarageEntry *car);
} GarageFilterAPI;
typedef struct {
    void *display;uint32_t count;
    void *rows[GARAGE_LIMIT];GarageEntry instances[GARAGE_LIMIT];
} GarageFilterStage;
typedef struct {
    void *page,*original,*selection,*display;
    uint32_t count,missing,mutated,updating;
    void *rows[GARAGE_LIMIT];GarageEntry instances[GARAGE_LIMIT];
    /* Heap-resident preparation space; never put a full inventory on the
     * native UI stack or overwrite the current projection before preparation. */
    GarageFilterStage stage;
} GarageFilter;
static int garage_filter_clear(GarageFilter *f,const GarageFilterAPI *api)
{
    if(!api->context() || f->updating)return 0;
    f->updating=1;
    int ok=1;
    if(f->page && f->display && f->mutated) {
        /* Keep all original and projected strong references until both the
         * list and its groups/selection have been restored. */
        if(api->restore)ok=api->restore(f->page,f->original,f->selection);
        else {
            ok=api->assign(f->page,f->original);
            if(!api->select(f->page,f->selection))ok=0;
            if(!api->groups(f->page))ok=0;
        }
        if(!ok) { f->updating=0;return 0; } /* Preserve recovery state. */
    }
    for(unsigned i=0;i<f->count;i++)api->release(f->rows[i]);
    if(f->display)api->release(f->display);
    /* Native clone bookkeeping pins each backing source. Drop projected
     * owners before its final row/source references, then the original page. */
    if(f->page && api->finished)api->finished(f->page);
    if(f->selection)api->release(f->selection);
    if(f->original)api->release(f->original);
    if(f->page)api->release(f->page);
    memset(f,0,sizeof(*f));return 1;
}
static int garage_filter_build(GarageFilter *f,const GarageFilterAPI *api,void *page,
                              const GarageEntry *cars,uint32_t owned_count)
{
    if(!api->context() || f->updating || !api->page_valid(page) || owned_count>GARAGE_LIMIT ||
       (owned_count && !cars))return 0;
    if(f->page && f->page!=page && !garage_filter_clear(f,api))return 0;
    int refresh=f->page==page;
    if(refresh && (!f->mutated || !f->original || !f->display))return 0;
    f->updating=1;
    GarageFilterStage *stage=&f->stage;
    void *source=NULL,*selection=NULL,*display=NULL,*current_selection=NULL;
    void *projection_selection=NULL;GarageEntry selected_instance={0};int selected_owned=0;
    if(refresh) {
        source=f->original;selection=f->selection;api->retain(source);api->retain(selection);
        /* This is a separate owned read of the CURRENT highlight. The first
         * selection remains pinned in f->selection solely for restoration. */
        if(!api->selection(page,&current_selection))goto fail;
        for(unsigned i=0;i<f->count;i++)if(f->rows[i]==current_selection) {
            selected_instance=f->instances[i];selected_owned=1;break;
        }
    } else {
        if(!api->collection(page,&source) || !source)goto fail;
        if(!api->selection(page,&selection))goto fail;
    }
    if(!api->create(&display) || !display)goto fail;
    uint32_t total=0,after=0;
    if(!api->count(source,&total) || total>GARAGE_LIMIT)goto fail;
    unsigned char used[GARAGE_LIMIT]={0};
    for(uint32_t i=0;owned_count && i<total;i++) {
        void *row=NULL;uint32_t model=0;
        if(!api->get(source,i,&row) || !row) { if(row)api->release(row);goto fail; }
        int known=api->model(row,&model),duplicate=0;
        for(unsigned j=0;j<stage->count;j++)if(stage->rows[j]==row)duplicate=1;
        unsigned match=owned_count;
        if(known && model && !duplicate) {
            /* A newly purchased instance may sort before an existing ID. Keep
             * the original row's surviving binding instead of exchanging it
             * with an independent clone on every account revision. */
            if(refresh)for(unsigned k=0;k<f->count;k++)if(f->rows[k]==row && f->instances[k].model==model) {
                for(unsigned j=0;j<owned_count;j++)if(!used[j] && cars[j].model==model &&
                        !memcmp(cars[j].id,f->instances[k].id,sizeof(cars[j].id)) &&
                        !(api->create_instance && cars[j].paint_kind)) { match=j;break; }
                break;
            }
            if(match==owned_count)
                for(unsigned j=0;j<owned_count;j++)if(!used[j] && cars[j].model==model &&
                        !(api->create_instance && cars[j].paint_kind)) { match=j;break; }
        }
        if(match<owned_count) {
            used[match]=1;stage->rows[stage->count]=row;stage->instances[stage->count++]=cars[match];
        } else api->release(row);
    }
    if(api->clone || api->create_model || api->create_instance)for(unsigned j=0;j<owned_count;j++)if(!used[j]) {
        void *template_row=NULL,*row=NULL,*replacement_fallback=NULL;
        /* Clones are inserted after existing same-model rows, so the first
         * matching row remains an original source template. */
        for(unsigned i=0;i<stage->count;i++)if(stage->instances[i].model==cars[j].model) {
            template_row=stage->rows[i];break;
        }
        /* Keep a surviving instance's independent row on account refresh rather
         * than manufacturing another facade and accumulating backup metadata. */
        if(refresh)for(unsigned i=0;i<f->count;i++)if(f->instances[i].model==cars[j].model &&
                !memcmp(f->instances[i].id,cars[j].id,sizeof(cars[j].id)) &&
                f->instances[i].paint_kind==cars[j].paint_kind && f->instances[i].paint_index==cars[j].paint_index) {
            unsigned used_row=0;
            for(unsigned k=0;k<stage->count;k++)if(stage->rows[k]==f->rows[i])used_row=1;
            if(!used_row) {
                if(!cars[j].paint_kind || !api->instance_current ||
                        api->instance_current(f->rows[i],&cars[j])) {
                    row=f->rows[i];api->retain(row);
                } else {
                    /* The committed projection pins this exact appearance
                     * until staging completes. Keep it visible if only its
                     * newly ready image source cannot manufacture a row. */
                    replacement_fallback=f->rows[i];
                }
            }
            break;
        }
        if(!row) {
            int made=api->create_instance && cars[j].paint_kind ? api->create_instance(page,&cars[j],&row):
                template_row ? (api->clone && api->clone(page,template_row,&row)):
                (api->create_model && api->create_model(page,cars[j].model,&row));
            if(!made || !row) {
                if(row)api->release(row);
                row=replacement_fallback;
                if(row)api->retain(row);
            }
        }
        if(!row)continue;
        uint32_t model=0;unsigned duplicate=0;
        for(unsigned i=0;i<stage->count;i++)if(stage->rows[i]==row)duplicate=1;
        if(duplicate || !api->model(row,&model) || model!=cars[j].model) {
            api->release(row);goto fail;
        }
        unsigned at=stage->count;
        for(unsigned i=0;i<stage->count;i++)if(stage->instances[i].model==model)at=i+1;
        memmove(stage->rows+at+1,stage->rows+at,(stage->count-at)*sizeof(*stage->rows));
        memmove(stage->instances+at+1,stage->instances+at,(stage->count-at)*sizeof(*stage->instances));
        stage->rows[at]=row;stage->instances[at]=cars[j];++stage->count;used[j]=1;
    }
    /* Populate once after ordering is final. The native group builder observes
     * adjacent copies together and never needs a post-application reorder. */
    for(unsigned i=0;i<stage->count;i++)if(!api->append(display,stage->rows[i]))goto fail;
    if(!api->count(source,&after) || after!=total || !api->count(display,&after) || after!=stage->count)goto fail;
    if(api->capture && !api->capture(page,stage->rows,stage->count))goto fail;
    projection_selection=stage->count ? stage->rows[0]:NULL;
    if(selected_owned)for(unsigned i=0;i<stage->count;i++)
        if(stage->instances[i].model==selected_instance.model &&
           !memcmp(stage->instances[i].id,selected_instance.id,sizeof(selected_instance.id))) {
            projection_selection=stage->rows[i];break;
        }
    if(refresh) {
        /* Keep the first original selection/collection. In particular, an
         * empty -> valid transition must not use the empty list as its source. */
        api->release(source);if(selection)api->release(selection);
    } else {
        f->original=source;f->selection=selection;f->page=page;api->retain(page);
    }
    stage->display=f->display;f->display=display;
    for(unsigned i=0;i<f->count;i++)api->release(f->rows[i]);
    memset(f->rows,0,sizeof(f->rows));memset(f->instances,0,sizeof(f->instances));
    f->count=stage->count;f->missing=owned_count-f->count;
    memcpy(f->rows,stage->rows,f->count*sizeof(*f->rows));
    memcpy(f->instances,stage->instances,f->count*sizeof(*f->instances));
    /* Stage row ownership has moved into the committed recovery state. */
    stage->count=0;
    f->mutated=1;
    int ok=api->assign(page,display) && api->select(page,projection_selection) && api->groups(page);
    if(stage->display)api->release(stage->display);
    if(current_selection)api->release(current_selection);
    memset(stage,0,sizeof(*stage));f->updating=0;
    if(!ok && !refresh)garage_filter_clear(f,api);
    return ok;
fail:
    for(unsigned i=0;i<stage->count;i++)api->release(stage->rows[i]);
    if(display)api->release(display);
    if(!refresh && api->finished)api->finished(page);
    if(current_selection)api->release(current_selection);
    if(selection)api->release(selection);if(source)api->release(source);
    memset(stage,0,sizeof(*stage));f->updating=0;return 0;
}
static int garage_filter_apply(GarageFilter *f,const GarageFilterAPI *api,void *page,
                              const GaragePresentation *p,const AccountView *account,uint64_t now)
{
    if(!garage_presentation_current(p,account,now))return 0;
    return garage_filter_build(f,api,page,p->cars,p->count);
}
/* An active account with no current inventory shows no cars. This path cannot
 * introduce a row or pretend that an expired server snapshot was validated. */
static int garage_filter_withhold(GarageFilter *f,const GarageFilterAPI *api,void *page)
{ return garage_filter_build(f,api,page,NULL,0); }
