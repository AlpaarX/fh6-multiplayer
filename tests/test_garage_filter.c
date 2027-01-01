#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "accounts/garage_filter.h"
typedef struct Object { unsigned refs,kind,model,count,paint_kind,paint_index;struct Object *rows[8],*list,*selected; } Object;
static unsigned alive,owner=1,fail_create,fail_append,fail_assign,fail_select,fail_groups,group_calls;
static unsigned clone_calls,fail_clone,wrong_clone;
static unsigned model_calls,model_pending,model_wrong;
static unsigned painted_calls,painted_pending,painted_wrong;
static void *forbidden_assignment;
static GarageFilter *reenter_filter;
static GarageFilterAPI api;
static Object *object(unsigned kind,unsigned model)
{ Object *p=calloc(1,sizeof(*p));assert(p);p->refs=1;p->kind=kind;p->model=model;++alive;return p; }
static void retain(void *p) { if(p)++((Object *)p)->refs; }
static void release(void *value)
{
    Object *p=value;assert(p && p->refs);
    if(--p->refs)return;
    for(unsigned i=0;i<p->count;i++)release(p->rows[i]);
    if(p->list)release(p->list);if(p->selected)release(p->selected);free(p);--alive;
}
static int context(void) { return owner; }
static int valid(void *p) { return p && ((Object *)p)->kind==3; }
static int collection(void *v,void **out) { *out=((Object *)v)->list;retain(*out);return 1; }
static int selection(void *v,void **out) { *out=((Object *)v)->selected;retain(*out);return 1; }
static int create(void **out) { if(fail_create)return 0;*out=object(2,0);return 1; }
static int count(void *p,uint32_t *out) { *out=((Object *)p)->count;return 1; }
static int get(void *v,uint32_t i,void **out)
{ Object *p=v;if(i>=p->count)return 0;*out=p->rows[i];retain(*out);return 1; }
static int model(void *v,uint32_t *out) { Object *p=v;*out=p->model;return p->kind==1; }
static int append(void *v,void *row)
{ if(fail_append)return 0;Object *p=v;assert(p->count<8);p->rows[p->count++]=row;retain(row);return 1; }
static int assign(void *v,void *list)
{
    assert(list!=forbidden_assignment);
    if(reenter_filter) {
        GarageFilter *f=reenter_filter;assert(f->updating);assert(!garage_filter_clear(f,&api));
        assert(!garage_filter_withhold(f,&api,v));
    }
    if(fail_assign) { --fail_assign;return 0; }Object *p=v;retain(list);release(p->list);p->list=list;return 1;
}
static int select_row(void *v,void *row)
{ if(fail_select) { --fail_select;return 0; }Object *p=v;retain(row);if(p->selected)release(p->selected);p->selected=row;return 1; }
static int groups(void *v)
{
    Object *p=v;++group_calls;if(fail_groups) { --fail_groups;return 0; }
    p->model=0;unsigned selected=p->selected==NULL;
    for(unsigned i=0;i<p->list->count;i++) {
        if(!i || p->list->rows[i]->model!=p->list->rows[i-1]->model)++p->model;
        if(p->list->rows[i]==p->selected)selected=1;
    }
    assert(selected);return 1;
}
static int clone_row(void *page,void *template_row,void **out)
{
    assert(valid(page));Object *r=template_row;assert(r->kind==1);*out=NULL;++clone_calls;
    if(fail_clone)return 0;
    *out=object(1,wrong_clone ? r->model+1:r->model);return 1;
}
static int materialize(void *page,uint32_t requested,void **out)
{
    assert(valid(page));++model_calls;*out=NULL;
    if(model_pending)return 0;
    *out=object(1,requested+!!model_wrong);return 1;
}
static int painted_instance(void *page,const GarageEntry *car,void **out)
{
    assert(valid(page) && car->paint_kind==1);++painted_calls;*out=NULL;
    if(painted_pending)return 0;
    Object *row=object(1,car->model+!!painted_wrong);row->paint_kind=car->paint_kind;row->paint_index=car->paint_index;
    *out=row;return 1;
}
static GarageFilterAPI api={.context=context,.page_valid=valid,.retain=retain,.release=release,
    .collection=collection,.selection=selection,.create=create,.count=count,.get=get,.model=model,
    .append=append,.assign=assign,.select=select_row,.groups=groups};
static void presentation(AccountView *a,GaragePresentation *p,unsigned copies,unsigned missing)
{
    memset(a,0,sizeof(*a));memset(p,0,sizeof(*p));a->active=a->ready=1;a->generation=1;a->updated=100;
    a->session[0]=1;a->room[0]=2;memset(a->account,'a',64);
    a->snapshot=(AccountSnapshot){.schema=1,.revision=2,.credits=1,.xp=0,.xp_per_level=1000,.level=1};
    memcpy(a->snapshot.account,a->account,65);strcpy(a->snapshot.name,"Server");
    p->ready=1;p->generation=1;p->revision=2;p->deadline=2000;p->count=copies+missing;
    memcpy(p->account,a->account,65);memcpy(p->session,a->session,16);memcpy(p->room,a->room,16);
    for(unsigned i=0;i<p->count;i++) { p->cars[i].id[15]=i+1;p->cars[i].model=i<copies ? 3176:999; }
}
int main(void)
{
    Object *page=object(3,0),*source=object(2,0);page->list=source;
    for(unsigned i=0;i<3;i++) { Object *row=object(1,i==1 ? 777:3176);append(source,row);release(row); }
    page->selected=source->rows[1];retain(page->selected);
    unsigned baseline=alive;GarageFilter *f=calloc(1,sizeof(*f));GaragePresentation *p=calloc(1,sizeof(*p));AccountView a;
    assert(f && p);presentation(&a,p,1,1);
    assert(garage_filter_apply(f,&api,page,p,&a,100));
    assert(page->list->count==1 && page->selected==source->rows[0] && f->count==1 && f->missing==1);
    assert(f->instances[0].id[15]==1 && f->instances[0].model==3176);
    assert(group_calls==1 && page->model==1);
    assert(garage_filter_clear(f,&api));assert(page->list==source && page->selected==source->rows[1] && alive==baseline);
    assert(group_calls==2 && page->model==3);
    presentation(&a,p,2,0);assert(garage_filter_apply(f,&api,page,p,&a,100));
    assert(f->count==2 && f->rows[0]!=f->rows[1] && f->instances[1].id[15]==2);
    assert(garage_filter_clear(f,&api) && alive==baseline);
    for(unsigned failure=0;failure<5;failure++) {
        fail_create=failure==0;fail_append=failure==1;fail_assign=failure==2;fail_select=failure==3;fail_groups=failure==4;
        assert(!garage_filter_apply(f,&api,page,p,&a,100));
        assert(page->list==source && page->selected==source->rows[1] && alive==baseline && !f->page);
        fail_create=fail_append=fail_assign=fail_select=fail_groups=0;
    }
    fail_groups=2;assert(!garage_filter_apply(f,&api,page,p,&a,100) && f->page);
    assert(garage_filter_clear(f,&api) && alive==baseline);
    owner=0;assert(!garage_filter_apply(f,&api,page,p,&a,100));owner=1;
    assert(!garage_filter_apply(f,&api,page,p,&a,2000) && alive==baseline);
    assert(garage_filter_withhold(f,&api,page) && !page->list->count && !page->selected);
    assert(garage_filter_clear(f,&api) && alive==baseline);
    presentation(&a,p,0,0);assert(garage_filter_apply(f,&api,page,p,&a,100) && !page->list->count && !page->selected);
    assert(garage_filter_clear(f,&api) && alive==baseline);
    /* Reproduce active inventory -> expiry -> disconnect without a transient
     * assignment of the full local garage during expiry. */
    presentation(&a,p,1,1);
    assert(garage_filter_apply(f,&api,page,p,&a,100));
    void *original_selection=f->selection;
    forbidden_assignment=source;
    assert(garage_filter_withhold(f,&api,page));
    assert(f->page==page && f->original==source && f->selection==original_selection);
    assert(!f->count && !f->missing && !page->list->count && !page->selected);
    forbidden_assignment=NULL;
    assert(garage_filter_clear(f,&api) && alive==baseline);
    assert(page->list==source && page->selected==source->rows[1]);
    /* Failure at each expiry operation still preserves disconnect recovery. */
    for(unsigned failure=0;failure<4;failure++) {
        assert(garage_filter_apply(f,&api,page,p,&a,100));
        fail_create=failure==0;fail_assign=failure==1;fail_select=failure==2;fail_groups=failure==3;
        assert(!garage_filter_withhold(f,&api,page) && f->original==source);
        fail_create=fail_assign=fail_select=fail_groups=0;
        assert(garage_filter_clear(f,&api) && alive==baseline);
        assert(page->list==source && page->selected==source->rows[1]);
    }
    /* A resumed snapshot and subsequent ownership changes must never assign
     * the full local list, even temporarily, or lose the first selection. */
    reenter_filter=f;
    assert(garage_filter_apply(f,&api,page,p,&a,100));
    forbidden_assignment=source;
    for(unsigned cycle=0;cycle<20;cycle++) {
        assert(garage_filter_withhold(f,&api,page) && !f->count);
        p->count=1;p->cars[0].model=777;p->cars[0].id[15]=cycle+10;
        assert(garage_filter_apply(f,&api,page,p,&a,100));
        assert(f->count==1 && f->rows[0]==source->rows[1]);
        assert(f->original==source && f->selection==source->rows[1]);
        p->cars[0].model=3176;p->cars[0].id[15]=cycle+40;
        assert(garage_filter_apply(f,&api,page,p,&a,100));
        assert(f->rows[0]==source->rows[0] && f->instances[0].id[15]==cycle+40);
    }
    /* Preparation failures must keep the current valid projection intact. */
    for(unsigned failure=0;failure<2;failure++) {
        Object *display=page->list,*selected=page->selected;unsigned prior_alive=alive;
        fail_create=failure==0;fail_append=failure==1;
        assert(!garage_filter_apply(f,&api,page,p,&a,100));
        assert(page->list==display && page->selected==selected && alive==prior_alive);
        assert(f->count==1 && !f->stage.count && !f->updating);
        fail_create=fail_append=0;
    }
    forbidden_assignment=NULL;
    assert(garage_filter_clear(f,&api) && alive==baseline);
    reenter_filter=NULL;
    /* Additional copies must keep their independent server IDs, sit next to
     * their model, and survive an earlier-sorting newly purchased ID. */
    api.clone=clone_row;presentation(&a,p,4,0);
    p->cars[0].model=3176;p->cars[0].id[15]=7;
    p->cars[1].model=3176;p->cars[1].id[15]=8;
    p->cars[2].model=777;p->cars[2].id[15]=9;
    p->cars[3].model=777;p->cars[3].id[15]=10;
    assert(garage_filter_apply(f,&api,page,p,&a,100));
    Object *copy777=f->rows[2];
    assert(f->count==4 && !f->missing && clone_calls==1 && copy777!=source->rows[1]);
    assert(f->rows[0]==source->rows[0] && f->rows[1]==source->rows[1] && f->rows[3]==source->rows[2]);
    assert(f->instances[1].id[15]==9 && f->instances[2].id[15]==10 && page->model==3);
    p->count=5;memmove(p->cars+1,p->cars,4*sizeof(*p->cars));p->cars[0].model=777;p->cars[0].id[15]=1;
    ++a.snapshot.revision;p->revision=a.snapshot.revision;
    assert(garage_filter_apply(f,&api,page,p,&a,100));
    assert(f->count==5 && !f->missing && clone_calls==2 && f->rows[1]==source->rows[1]);
    assert(f->instances[1].id[15]==9 && f->instances[2].id[15]==1 && f->instances[3].id[15]==10);
    assert(f->rows[3]==copy777 && f->rows[2]!=copy777 && f->rows[4]==source->rows[2]);
    unsigned stable_calls=clone_calls,stable_alive=alive;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && clone_calls==stable_calls && alive==stable_alive);
    /* Refused factories withhold only the unsupported copy; an invalid native
     * result or collection insertion failure keeps the prior projection intact. */
    p->count=6;p->cars[5]=p->cars[0];p->cars[5].id[15]=11;
    Object *prior_display=page->list;unsigned prior_alive=alive;
    wrong_clone=1;
    assert(!garage_filter_apply(f,&api,page,p,&a,100) && page->list==prior_display && alive==prior_alive);
    wrong_clone=0;fail_append=1;
    assert(!garage_filter_apply(f,&api,page,p,&a,100) && page->list==prior_display && alive==prior_alive);
    fail_append=0;fail_clone=1;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->count==5 && f->missing==1);
    fail_clone=0;
    assert(garage_filter_withhold(f,&api,page) && !f->count && !page->list->count);
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->count==6 && !f->missing);
    assert(garage_filter_clear(f,&api) && alive==baseline && page->list==source);
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->count==6);
    assert(garage_filter_clear(f,&api) && alive==baseline);
    /* Missing catalogue models materialize only when ready, and surviving
     * exact instances reuse their row across revisions and other purchases. */
    api.create_model=materialize;presentation(&a,p,1,1);model_pending=1;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->missing==1 && model_calls==1);
    Object *pending_display=page->list;unsigned pending_alive=alive;
    model_pending=0;model_wrong=1;
    assert(!garage_filter_apply(f,&api,page,p,&a,100) && page->list==pending_display && alive==pending_alive);
    model_wrong=0;fail_append=1;
    assert(!garage_filter_apply(f,&api,page,p,&a,100) && page->list==pending_display && alive==pending_alive);
    fail_append=0;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->count==2 && !f->missing);
    Object *catalogue=f->rows[1];assert(catalogue->model==999 && f->instances[1].id[15]==2);
    unsigned materialized=model_calls;
    ++a.snapshot.revision;p->revision=a.snapshot.revision;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->rows[1]==catalogue && model_calls==materialized);
    p->count=3;p->cars[2]=p->cars[1];p->cars[2].id[15]=3;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->count==3 && f->rows[1]==catalogue &&
        f->rows[2]!=catalogue && f->instances[2].id[15]==3 && model_calls==materialized);
    /* Removing one exact instance preserves the other catalogue copy. */
    Object *survivor=f->rows[2];p->cars[1]=p->cars[2];p->count=2;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->rows[1]==survivor && f->instances[1].id[15]==3);
    assert(garage_filter_withhold(f,&api,page) && !f->count && !f->missing);
    model_pending=1;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->count==1 && f->missing==1);
    assert(garage_filter_clear(f,&api) && alive==baseline && page->list==source);
    /* Painted copies must use a private factory even when the native garage
     * already contains the same model. Red index0 remains valid factory paint. */
    api.create_instance=painted_instance;model_pending=0;presentation(&a,p,3,0);
    p->cars[1].paint_kind=1;p->cars[1].paint_index=2;
    p->cars[2].paint_kind=1;p->cars[2].paint_index=0;
    assert(garage_filter_withhold(f,&api,page));forbidden_assignment=source;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->count==3 && !f->missing && painted_calls==2);
    Object *yellow=f->rows[1],*private_red=f->rows[2];
    assert(f->rows[0]==source->rows[0] && yellow!=source->rows[0] && yellow!=source->rows[2] &&
           yellow!=private_red && yellow->paint_index==2 && private_red->paint_kind==1 && private_red->paint_index==0);
    unsigned painted_stable=painted_calls;unsigned painted_alive=alive;
    ++a.snapshot.revision;p->revision=a.snapshot.revision;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && painted_calls==painted_stable && alive==painted_alive &&
           f->rows[1]==yellow && f->rows[2]==private_red);
    /* Paint refresh changes only the matching exact instance's private row. */
    p->cars[1].paint_index=0;++a.snapshot.revision;p->revision=a.snapshot.revision;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && painted_calls==painted_stable+1 &&
           f->rows[1]!=yellow && ((Object *)f->rows[1])->paint_index==0 && f->rows[2]==private_red && f->instances[1].id[15]==2);
    p->cars[1].paint_kind=0;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->rows[1]==source->rows[2] && f->rows[2]==private_red);
    Object *paint_display=page->list;unsigned paint_alive=alive;
    p->count=4;p->cars[3]=p->cars[2];p->cars[3].id[15]=4;p->cars[3].paint_index=2;painted_wrong=1;
    assert(!garage_filter_apply(f,&api,page,p,&a,100) && page->list==paint_display && alive==paint_alive);
    painted_wrong=0;painted_pending=1;
    assert(garage_filter_apply(f,&api,page,p,&a,100) && f->count==3 && f->missing==1 && f->rows[2]==private_red);
    painted_pending=0;forbidden_assignment=NULL;
    assert(garage_filter_clear(f,&api) && alive==baseline && page->list==source);
    release(page);assert(!alive);free(f);free(p);
    puts("garage filter: exact-copy/paint refresh isolation, private painted factory, catalogue readiness/rollback, revocation and balanced cleanup PASS");return 0;
}
