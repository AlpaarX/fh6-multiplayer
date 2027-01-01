#include <assert.h>
#include <stdio.h>
#include "accounts/garage_rows.h"
typedef struct { uint32_t model;int kind;unsigned references; } Row;
static Row rows[]={{3176,1,1},{123,1,1},{3176,1,1},{0,0,1}};
static unsigned count_value=4,gets,releases,count_calls,fail_at=99,model_fail,thread_ok=1,changed,return_on_failure;
static int context(void *c) { (void)c;return thread_ok; }
static int count(void *c,void *list,uint32_t *out)
{ (void)c;(void)list;*out=count_value+(changed && count_calls++);return 1; }
static int get(void *c,void *list,uint32_t i,void **out)
{
    (void)c;(void)list;++gets;
    if(i!=fail_at || return_on_failure) { *out=&rows[i];++rows[i].references; }
    return i!=fail_at;
}
static int kind(void *c,void *p) { (void)c;return ((Row *)p)->kind; }
static int model(void *c,void *p,uint32_t *out) { (void)c;*out=((Row *)p)->model;return !model_fail; }
static void release(void *c,void *p) { (void)c;--((Row *)p)->references;++releases; }
static void reset(void)
{ count_value=4;gets=releases=count_calls=model_fail=changed=return_on_failure=0;fail_at=99;thread_ok=1; }
static void balanced(void) { for(unsigned i=0;i<4;i++)assert(rows[i].references==1); }
int main(void)
{
    GarageRowsAPI api={context,count,get,kind,model,release,NULL};GarageRowsResult out={0};int list=0;
    assert(garage_rows_observe(&api,&list,3176,&out));balanced();
    assert(out.total==4 && out.records==3 && out.matching==2 && out.other==1 && out.presentation==1);
    assert(gets==4 && releases==4);
    GarageRowsResult saved=out;
    for(unsigned i=0;i<4;i++) {
        reset();fail_at=i;assert(!garage_rows_observe(&api,&list,3176,&out));balanced();assert(!memcmp(&out,&saved,sizeof(out)));
        return_on_failure=1;assert(!garage_rows_observe(&api,&list,3176,&out));balanced();
    }
    reset();model_fail=1;assert(!garage_rows_observe(&api,&list,3176,&out));balanced();
    reset();rows[1].kind=-1;assert(!garage_rows_observe(&api,&list,3176,&out));balanced();rows[1].kind=1;
    reset();changed=1;assert(!garage_rows_observe(&api,&list,3176,&out));balanced();
    reset();count_value=4097;assert(!garage_rows_observe(&api,&list,3176,&out) && !gets);
    reset();thread_ok=0;assert(!garage_rows_observe(&api,&list,3176,&out) && !gets);
    reset();count_value=0;assert(garage_rows_observe(&api,&list,3176,&out) && !out.total && !gets);
    puts("garage rows: bounded UI-thread reads, balanced row lifetimes, coherent counts and atomic results PASS");
    return 0;
}
