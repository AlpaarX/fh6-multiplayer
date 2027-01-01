#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "accounts/garage_filter.h"
#include "accounts/garage_filter_shared.h"
/* Real admission, request transfer and popup action code. Only engine callees
 * are stubs; sparse metadata belongs to this isolated fixture process. */
static uintptr_t gf_image=UINT64_C(0x140000000);
static GarageFilterShared storage,*shared=&storage;
static GarageFilter filter_storage,*filter=&filter_storage;
static HANDLE mutex;
static volatile LONG retired;
static AccountViewTicket applied_ticket;
static uint64_t gs_serial;
static unsigned owner=1,actions_guard=1,gdp_programmatic;
static uintptr_t address(unsigned);
static int gf_context(void) { return owner; }
#define GARAGE_FILTER_ADDRESS(rva) address(rva)
#define GARAGE_DELIVERY_ACTIONS_GUARD() actions_guard
#include "accounts/garage_delivery_native.h"
static void fail(unsigned line) { printf("delivery fixture failed at %u\n",line);fflush(NULL);ExitProcess(2); }
#define check(x) do { if(!(x))fail(__LINE__); } while(0)
static unsigned char module_data[0x200],control[0x18],root[16],context[0x100];
static uintptr_t slots[2],pending_requests[3];
static uintptr_t app[0x200/8],hub[0x180/8],builder[2],database[2];
static unsigned char request_data[0x60],second_request[0x60],resource[0xA0];
static unsigned allocations,destructions,frees,copies,preparations,forwards,request_refs;
static unsigned allocation_fail,prepare_fail,tail_mutation,source_mutation,revoke_during_prepare,nest_prepare;
static void *allocated[32];static unsigned allocated_count;
static void *new_parameters(void)
{
    void *p=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,0x6E0);check(p!=NULL);
    check(allocated_count<32);allocated[allocated_count++]=p;++allocations;return p;
}
static void *native_allocate(size_t bytes) { check(bytes==0x6E0);return allocation_fail ? NULL:new_parameters(); }
static void native_copy(void *to,void *from) { ++copies;memcpy(to,from,0x6E0); }
static void native_destroy(void *p) { check(p!=NULL);++destructions; }
static void native_free(void *p,size_t bytes)
{
    check(bytes==0x6E0);unsigned i=0;for(;i<allocated_count;i++)if(allocated[i]==p)break;
    check(i<allocated_count);allocated[i]=allocated[--allocated_count];++frees;HeapFree(GetProcessHeap(),0,p);
}
static void native_retain(void *p) { check(p==request_data);++request_refs; }
static void native_release(void *p) { check(p==request_data && request_refs>1);--request_refs; }
static void native_update(void *p,float dt) { check(p==module_data && dt==1.25f);++forwards; }
static void set_name(unsigned char *p) { memset(p,0,32);memcpy(p,"FER_F50_95",10);*(uint64_t *)(p+16)=10;*(uint64_t *)(p+24)=15; }
int SPAWN_ABI spawn_prepare_remote(void *opaque,void *p)
{
    SpawnCommand *command=opaque;++preparations;check(command->requested_car_id==342);
    if(prepare_fail)return 19;
    *(uint32_t *)p=342;*(uintptr_t *)((char *)p+0x298)=(uintptr_t)resource;
    set_name((unsigned char *)p+0x310);set_name((unsigned char *)p+0x330);strcpy(command->resolved_model,"FER_F50_95");
    if(tail_mutation)((unsigned char *)p)[0x400]^=1;
    if(source_mutation)((unsigned char *)*(void **)(request_data+0x10))[0x500]^=1;
    if(revoke_during_prepare)shared->view.count=0;
    if(nest_prepare) { nest_prepare=0;gdn_update(module_data,1.25f); }
    return 0;
}
typedef struct { uintptr_t vt;uint32_t refs,model,id;unsigned char pad[0x60-20];void *source; } Row;
typedef struct { uintptr_t vt;uint32_t refs;unsigned char pad[0xB8-12];void *data; } Source;
typedef struct { unsigned count;Row *rows[3]; } List;
static unsigned char page[0x600],popup[0x500],choice[0x50];
static Row target,donor_current,donor_other;static Source target_source,donor_source;static uintptr_t table_kind;
static List original;
static unsigned native_dispatch,current_id=24;
static void gf_retain(void *p) { if(p)++*(uint32_t *)((char *)p+8); }
static void gf_release(void *p) { if(p) { check(*(uint32_t *)((char *)p+8)>1);--*(uint32_t *)((char *)p+8); } }
static int gf_page_valid(void *p) { return p==page && page[0x3E1]; }
static int gf_model(void *p,uint32_t *out) { *out=((Row *)p)->model;return !!*out; }
static int gf_count(void *p,uint32_t *out) { check(p==&original);*out=original.count;return 1; }
static int gf_get(void *p,uint32_t index,void **out) { check(p==&original && index<original.count);*out=original.rows[index];gf_retain(*out);return 1; }
static uint32_t native_id(void *p,const char *name) { check(name==(const char *)(gf_image+0x6480138));return ((Row *)p)->id; }
static void *native_profile(void) { return &current_id; }
static uint32_t native_current(void *p) { check(p==&current_id);return current_id; }
static void *native_selected(void *p) { check(p==popup);return choice; }
static void native_dispatch_car(void *p,void *row,uint32_t id)
{ check(p==page && row==&target && id==25);++native_dispatch; }
typedef void (*Ref)(void *);typedef int (*Activate)(void *,void *,void *);
static void *popup_context;static Ref popup_release;static Activate popup_activate;
static int gdp_open(void *p,void *ctx,Ref retain,Ref release,Activate activate)
{ check(p==page && !popup_context);retain(ctx);popup_context=ctx;popup_release=release;popup_activate=activate;return 1; }
#include "accounts/garage_delivery_actions_native.h"
static uintptr_t address(unsigned rva)
{
    switch(rva) {
    case 0x42E0B0:return (uintptr_t)native_allocate;
    case 0x29849E0:return (uintptr_t)native_copy;
    case 0x2987B10:return (uintptr_t)native_destroy;
    case 0x42E0D0:return (uintptr_t)native_free;
    case 0x8A8690:return (uintptr_t)native_retain;
    case 0x8A3540:return (uintptr_t)native_release;
    case 0x19E0D30:return (uintptr_t)native_update;
    case 0x30B3B70:return (uintptr_t)native_id;
    case 0x4E80500:return (uintptr_t)native_profile;
    case 0x9A3080:return (uintptr_t)native_current;
    case 0x50DBE50:return (uintptr_t)native_selected;
    case 0x4DC5D40:return (uintptr_t)native_dispatch_car;
    default:return gf_image+rva; /* Uncalled stock preparation function slots. */
    }
}
static void fresh(void)
{
    uint64_t now=GetTickCount64();memset(shared,0,sizeof(*shared));shared->magic=GARAGE_FILTER_MAGIC;shared->bytes=sizeof(*shared);
    shared->enabled=1;shared->heartbeat=now;AccountView *a=&shared->account;
    a->active=a->ready=1;a->generation=1;a->updated=now;a->session[0]=1;a->room[0]=2;memset(a->account,'c',64);
    a->snapshot=(AccountSnapshot){.schema=1,.revision=7,.level=1,.xp_per_level=1000};memcpy(a->snapshot.account,a->account,65);strcpy(a->snapshot.name,"Server");
    GaragePresentation *v=&shared->view;v->ready=1;v->count=2;v->generation=1;v->revision=7;v->deadline=now+2000;
    memcpy(v->session,a->session,16);memcpy(v->room,a->room,16);memcpy(v->account,a->account,65);
    v->cars[0].model=v->cars[1].model=342;v->cars[0].id[15]=1;v->cars[1].id[15]=2;
    applied_ticket=account_view_ticket(a);allocation_fail=prepare_fail=tail_mutation=source_mutation=revoke_during_prepare=nest_prepare=0;
    retired=0;gdn_status=GDN_IDLE;gdn_error=0;pending_requests[0]=pending_requests[1]=0;
    *(uintptr_t *)(module_data+0x120)=(uintptr_t)pending_requests;*(uintptr_t *)(module_data+0x128)=(uintptr_t)pending_requests;
    *(uintptr_t *)(module_data+0x130)=(uintptr_t)(pending_requests+3);
    check(gdn_tick(1));
}
static GarageSelectionCommit event(unsigned which)
{
    GarageSelectionCommit e={.serial=gdn_seen_serial+1,.generation=1,.revision=7,.model=342};e.session[0]=1;e.instance[15]=(unsigned char)which;return e;
}
static void arm(unsigned which)
{
    GarageSelectionCommit e=event(which);check(gdn_arm(&e,4147,GetTickCount64()));shared->committed=e;
}
static void enqueue(void)
{
    memset(request_data,0,sizeof(request_data));*(uintptr_t *)request_data=gf_image+0x693FD40;
    void *p=new_parameters();*(uint32_t *)p=4147;((unsigned char *)p)[0x400]=0x5A;((unsigned char *)p)[0x500]=0xA5;
    *(void **)(request_data+0x10)=p;request_data[0x28]=3;request_refs=1;
    pending_requests[0]=(uintptr_t)request_data;*(uintptr_t *)(module_data+0x128)=(uintptr_t)(pending_requests+1);
}
static void finish_request(void)
{
    if(*(void **)(request_data+0x10))gdn_free_parameters(*(void **)(request_data+0x10));
    *(void **)(request_data+0x10)=NULL;check(!allocated_count && allocations==frees && destructions==frees);
    check(gdn_retire() && gdn_idle() && *(LONG *)(control+8)==1);
}
static void close_popup(void) { popup_release(popup_context);popup_context=NULL; }
void entry(void)
{
    unsigned regions[]={0xA880000,0xA810000,0xA960000,0xA820000,0xA8A0000,0x64B0000,0x6C90000,0x6A50000,0x6930000};
    for(unsigned i=0;i<sizeof(regions)/sizeof(*regions);i++)check(VirtualAlloc((void *)(gf_image+regions[i]),0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)==(void *)(gf_image+regions[i]));
    *(uintptr_t *)(gf_image+0xA882A18)=(uintptr_t)root;*(uintptr_t *)(root+8)=(uintptr_t)context;
    *(uintptr_t *)context=gf_image+0x6E100A0;*(uintptr_t *)(context+0xE8)=(uintptr_t)slots;
    slots[0]=(uintptr_t)module_data;slots[1]=(uintptr_t)control;*(uintptr_t *)module_data=gf_image+0x693C1B8;
    *(uintptr_t *)control=gf_image+0x6A5A6B0;*(LONG *)(control+8)=*(LONG *)(control+12)=1;
    *(uintptr_t *)(gf_image+0x6A5A6B0)=gf_image+0x6DDEC0;*(uintptr_t *)(gf_image+0x6A5A6B8)=gf_image+0x41AE50;
    *(DWORD *)(gf_image+0xA96EEAC)=GetCurrentThreadId();
    *(uintptr_t *)(gf_image+0xA82A8C0)=(uintptr_t)app;app[0]=gf_image+0x6572530;app[0x1D8/8]=(uintptr_t)builder;builder[0]=gf_image+0x64B1870;
    *(uintptr_t *)(gf_image+0x64B18B0)=gf_image+0x96CAD0;
    *(uintptr_t *)(gf_image+0xA8AC0C8)=(uintptr_t)hub;hub[0]=gf_image+0x6572530;hub[0x160/8]=(uintptr_t)database;database[0]=gf_image+0x6C944B0;
    *(uintptr_t *)(gf_image+0x6C944C0)=gf_image+0x53FDB0;*(uintptr_t *)(gf_image+0x6C944C8)=gf_image+0x53D500;
    *(uintptr_t *)(gf_image+0x693FD50)=gf_image+0x8A8690;*(uintptr_t *)(gf_image+0x693FD58)=gf_image+0x8A3540;
    *(uintptr_t *)resource=gf_image+0x6F91918;*(uint32_t *)(resource+0x8C)=342;
    gdn_private_vt[1+0x90/8]=(uintptr_t)gdn_update;gdn_guarded=1;mutex=CreateMutexW(NULL,FALSE,NULL);check(mutex!=NULL);
    fresh();arm(1);enqueue();void *old=*(void **)(request_data+0x10);nest_prepare=1;
    unsigned calls=forwards;gdn_update(module_data,1.25f);
    check(gdn_status==GDN_DELIVERED && gdn_error==0 && gdn_delivered_target==342 && gdn_consumed_serial==shared->committed.serial);
    GarageDeliveryToken delivered=gdn_delivered_token;
    check(!memcmp(&delivered,&gdn_token,sizeof(delivered)) && delivered.instance[15]==1);
    check(*(void **)(request_data+0x10)!=old && **(uint32_t **)(request_data+0x10)==342 && request_refs==1 && forwards==calls+2);
    unsigned once=preparations;gdn_update(module_data,1.25f);check(preparations==once);finish_request();
    for(unsigned scenario=0;scenario<5;scenario++) {
        fresh();arm(1);check(!memcmp(&delivered,&gdn_delivered_token,sizeof(delivered)));enqueue();old=*(void **)(request_data+0x10);
        if(!scenario)allocation_fail=1;else if(scenario==1)prepare_fail=1;else if(scenario==2)tail_mutation=1;
        else if(scenario==3)source_mutation=1;else revoke_during_prepare=1;
        gdn_update(module_data,1.25f);check(gdn_status==GDN_FAILED && *(void **)(request_data+0x10)==old && *(uint32_t *)old==4147 && request_refs==1);
        check(!memcmp(&delivered,&gdn_delivered_token,sizeof(delivered)));finish_request();
    }
    fresh();GarageSelectionCommit invalid=event(3);check(!gdn_arm(&invalid,4147,GetTickCount64()));
    arm(1);GarageSelectionCommit newer=event(2);check(gdn_arm(&newer,4147,GetTickCount64()));shared->committed=newer;
    enqueue();gdn_update(module_data,1.25f);check(gdn_status==GDN_DELIVERED && gdn_token.instance[15]==2);
    check(gdn_delivered_token.instance[15]==2 && !memcmp(&gdn_token,&gdn_delivered_token,sizeof(gdn_token)));finish_request();
    fresh();enqueue();invalid=event(1);check(!gdn_arm(&invalid,4147,GetTickCount64()));finish_request();
    fresh();arm(1);enqueue();shared->committed.serial++;gdn_update(module_data,1.25f);check(gdn_status==GDN_CANCELLED && **(uint32_t **)(request_data+0x10)==4147);finish_request();
    fresh();arm(1);enqueue();gdn_token.deadline=GetTickCount64();gdn_update(module_data,1.25f);check(gdn_status==GDN_FAILED && gdn_error==GDN_ERROR_DEADLINE);finish_request();
    fresh();arm(1);enqueue();*(DWORD *)(gf_image+0xA96EEAC)=GetCurrentThreadId()+1;
    gdn_update(module_data,1.25f);check(gdn_status==GDN_CANCELLED && gdn_error==GDN_ERROR_CONTEXT && **(uint32_t **)(request_data+0x10)==4147);
    *(DWORD *)(gf_image+0xA96EEAC)=GetCurrentThreadId();finish_request();
    fresh();arm(1);enqueue();memcpy(second_request,request_data,sizeof(second_request));pending_requests[1]=(uintptr_t)second_request;
    *(uintptr_t *)(module_data+0x128)=(uintptr_t)(pending_requests+2);gdn_update(module_data,1.25f);check(gdn_status==GDN_FAILED && gdn_error==GDN_ERROR_QUEUE);finish_request();
    fresh();arm(1);gdn_inflight=1;check(!gdn_retire() && gdn_installed && gdn_workspace && *(LONG *)(control+8)==2);
    gdn_inflight=0;check(gdn_retire() && gdn_idle() && *(LONG *)(control+8)==1);
    /* Actual action context: cancel never commits; explicit confirmation binds
     * exact instance and chooses a different current native transport Id. */
    fresh();gs_serial=gdn_seen_serial;table_kind=gf_image+0x6C94A30;target_source=(Source){.vt=gf_image+0x6E4A060,.refs=1,.data=&table_kind};
    donor_source=(Source){.vt=gf_image+0x6E4A1D8,.refs=1,.data=&table_kind};
    target=(Row){.vt=gf_image+0x6E25248,.refs=1,.model=342,.id=342,.source=&target_source};
    donor_current=(Row){.vt=gf_image+0x6E25248,.refs=1,.model=4147,.id=24,.source=&donor_source};
    donor_other=(Row){.vt=gf_image+0x6E25248,.refs=1,.model=3176,.id=25,.source=&donor_source};
    *(uintptr_t *)page=gf_image+0x7043360;*(uint32_t *)(page+8)=1;page[0x3E1]=1;
    *(void **)(page+0x4D0)=&original;original=(List){.count=2,.rows={&donor_current,&donor_other}};
    filter->page=page;filter->display=&original;filter->original=&original;filter->count=1;filter->rows[0]=&target;filter->instances[0]=shared->view.cars[0];
    *(uintptr_t *)popup=gf_image+0x70EAF38;popup[0x3E1]=1;*(uintptr_t *)choice=gf_image+0x6E285E8;
    check(gda_select(page,&target));check(!shared->committed.serial && !native_dispatch);close_popup();
    check(target.refs==1 && donor_source.refs==1 && target_source.refs==1 && *(uint32_t *)(page+8)==1);
    check(gda_select(page,&target));shared->view.count=0;check(!popup_activate(popup_context,page,popup));close_popup();check(!native_dispatch);
    shared->view.count=2;check(gda_select(page,&target));check(popup_activate(popup_context,page,popup));
    check(native_dispatch==1 && shared->committed.model==342 && shared->committed.instance[15]==1 && gdn_token.donor==3176);
    check(!popup_activate(popup_context,page,popup));close_popup();check(target.refs==1 && donor_other.refs==1 && donor_source.refs==1 && target_source.refs==1);
    check(gdn_retire() && gdn_idle() && copies==preparations);CloseHandle(mutex);
    puts("garage delivery: exact intents, supersession, revocation, deep-copy transfer/failure ownership, reentry, action cancel and cleanup PASS");fflush(NULL);ExitProcess(0);
}
