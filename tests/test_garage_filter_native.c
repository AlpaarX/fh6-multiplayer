#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
static uintptr_t fixture_address(unsigned);
static int fixture_context(void);
static void fixture_notify(void *,void *);
static int fixture_attachment(void *);
static int fixture_lookup(void **);
static int clone_guard_enabled=1;
#define GARAGE_FILTER_ADDRESS(rva) fixture_address(rva)
#define GARAGE_FILTER_CONTEXT() fixture_context()
#define GARAGE_FILTER_NOTIFY(p,d) fixture_notify(p,d)
#define GARAGE_FILTER_PAGE_ATTACHMENT(p) fixture_attachment(p)
#define GARAGE_FILTER_LOOKUP_PAGE(p) fixture_lookup(p)
#define GARAGE_FILTER_CLONE_GUARD() clone_guard_enabled
/* Exercise the real queued-work body, not a separate model of its lifecycle. */
#include "accounts/garage_filter_native.c"
typedef struct {
    uintptr_t vt;uint32_t refs,model;unsigned char pad[0x60-16];
    void *source;uint32_t index;unsigned char pad6c[7],selected,start,pad75[3];
    void *label,*command;uint32_t key;
} Row;
typedef struct { uintptr_t vt;uint32_t refs;unsigned char pad[0xB8-12];void *data; } Source;
typedef struct { uintptr_t vt;uint32_t refs;unsigned char pad[0x20-12];uintptr_t interface;void *page,*row; } ActionOwner;
typedef struct {
    uintptr_t vt;uint32_t refs;unsigned char pad[0x48-12];uintptr_t interface,other_interface;
    unsigned char text[16];uint64_t length,capacity;uint32_t key,pad7c;ActionOwner *owner;
} Command;
_Static_assert(offsetof(Row,source)==0x60 && offsetof(Row,index)==0x68 && offsetof(Row,label)==0x78 && offsetof(Row,command)==0x80,"native row ABI");
_Static_assert(offsetof(Command,text)==0x58 && offsetof(Command,key)==0x78 && offsetof(ActionOwner,interface)==0x20,"native command ABI");
typedef struct { uintptr_t vt;uint32_t refs;unsigned char pad[0x28-12];uintptr_t interface;
    unsigned count;Row *rows[8]; } List;
static unsigned owner=1,live_lists,live_rows,live_groups,notifications,group_calls,select_calls;
static unsigned live_commands,live_action_owners,clone_factories,fail_owner_factory,fail_command_factory,fail_insert,wrong_factory_result;
static Source backing;static uintptr_t backing_data;
/* Native activation and subscription registry membership are independent.
 * Registry values: 1 registered, 0 absent, -1 unreadable/unknown. */
static int registry_page=1;
static unsigned forbidden_calls;
static int fixture_catalogue_ready=1;
static unsigned char page[0x5A0];static Row separator,control,label,alternate_label;
static uintptr_t delivery_slots[2];static unsigned char delivery_module[0x200];
/* This projection fixture starts with an externally installed, idle CarCache
 * observer. Its admission/replacement/lifetime behavior has its own fixture;
 * here it must not turn unrelated row-restoration checks into guard failures. */
static void projection_work(void)
{
    if(!gdn_installed) {
        *(uintptr_t *)delivery_module=(uintptr_t)(gdn_private_vt+1);
        delivery_slots[0]=(uintptr_t)delivery_module;gdn_index=0;
        gdn_module=(uintptr_t)delivery_module;gdn_installed=1;
    }
    gcf_ready=fixture_catalogue_ready; /* Native catalogue loader has a separate ABI fixture. */
    invoke(NULL);
}
int SPAWN_ABI spawn_prepare_remote(void *command,void *parameters)
{ (void)command;(void)parameters;ExitProcess(3);return 1; }
static void fixture_check(int yes,unsigned line)
{ if(!yes) { printf("garage native fixture failed at line %u\n",line);fflush(NULL);ExitProcess(2); } }
#define check(yes) fixture_check((yes),__LINE__)
static Command *command_new(void)
{
    Command *c=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*c));check(c!=NULL);
    c->vt=gf_image+0x6C371E0;c->refs=1;c->interface=gf_image+0x6C37290;
    c->length=3;c->capacity=15;c->key=42;memcpy(c->text,"row",4);++live_commands;return c;
}
static int fixture_context(void) { return owner; }
static int fixture_attachment(void *p) { check(p==page);return registry_page; }
static int fixture_lookup(void **out) { *out=registry_page==1 ? page:NULL;return registry_page>=0; }
static List *list_new(void)
{
    List *p=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*p));check(p!=NULL);
    p->vt=gf_image+0x7031DB0;p->refs=1;p->interface=gf_image+0x7031E30;++live_lists;return p;
}
static void final_release(void *p)
{
    if(*(uintptr_t *)p==gf_image+0x7031DB0) {
        List *list=p;for(unsigned i=0;i<list->count;i++)gf_release(list->rows[i]);--live_lists;
    } else if(*(uintptr_t *)p==gf_image+0x7023FA0)--live_groups;
    else if(*(uintptr_t *)p==gf_image+0x6C371E0) {
        Command *c=p;if(c->owner)gf_release(c->owner);--live_commands;
    } else if(*(uintptr_t *)p==gf_image+0x6C37318) {
        ActionOwner *a=p;check(a->page==page && a->row && backing.refs>1);--live_action_owners;
    } else {
        check(*(uintptr_t *)p==gf_image+0x6E25248);
        Row *r=p;gf_release(r->label);if(r->command)gf_release(r->command);--live_rows;
    }
    HeapFree(GetProcessHeap(),0,p);
}
static void **native_create(void **out) { *out=list_new();return out; }
static uint32_t native_count(void *interface)
{ List *p=(void *)((char *)interface-0x28);check(p->interface==gf_image+0x7031E30);return p->count; }
static void **native_get(void *interface,void **out,uint32_t index)
{ List *p=(void *)((char *)interface-0x28);check(index<p->count);*out=p->rows[index];gf_retain(*out);return out; }
static uint32_t native_model(void *p,const char *label)
{ check(label==(const char *)(gf_image+0x64802F8));return ((Row *)p)->model; }
static void native_insert(void *v,uint32_t index,void *row)
{ List *p=v;check(index==p->count && index<8);if(fail_insert)return;p->rows[p->count++]=row;gf_retain(row); }
static void **native_clone(void *self,void **out,void *source,uint32_t index)
{
    check(self==&backing && source==&backing && index<3 && backing.refs>1);++clone_factories;
    Row *r=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*r));check(r!=NULL);
    *r=(Row){.vt=gf_image+0x6E25248,.refs=1,.model=index==1 ? 777:3176,
        .source=source,.index=index,.label=&label,.key=UINT32_MAX,.start=1};
    gf_retain(&label);++live_rows;*out=r;return wrong_factory_result ? NULL:out;
}
static void **native_action_owner(void **out,void *callback)
{
    *out=NULL;if(fail_owner_factory)return out;
    uintptr_t *words=callback;check(words[0]==gf_image+0x703D4A0 && (void *)words[1]==page && (void *)words[7]==callback);
    Row *row=(void *)words[2];check(row && row->vt==gf_image+0x6E25248 && !row->command && row->source==&backing);
    ActionOwner *a=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*a));check(a!=NULL);
    a->vt=gf_image+0x6C37318;a->refs=1;a->interface=gf_image+0x6C37358;a->page=page;a->row=row;
    ++live_action_owners;*out=a;return out;
}
static void **native_action_command(void **out,const void *text,uint32_t key,void *interface)
{
    *out=NULL;if(fail_command_factory)return out;
    ActionOwner *a=(void *)((char *)interface-0x20);
    check(a->interface==gf_image+0x6C37358 && key==42 && *(const uint64_t *)((const char *)text+16)==3);
    Command *c=command_new();c->owner=a;gf_retain(a);*out=c;return out;
}
static void **native_collection(void **out,void *descriptor,void *p)
{ check(p==page && descriptor==(void *)(gf_image+0xAB13800));*out=*(void **)(page+0x4D0);gf_retain(*out);return out; }
static void **native_selection(void **out,void *descriptor,void *p)
{ check(p==page && descriptor==(void *)(gf_image+0xAB13980));*out=*(void **)(page+0x4C0);gf_retain(*out);return out; }
static void native_select(void *p,void *row)
{
    check(p==page && *(void **)(page+0x508));++select_calls;List *list=*(List **)(page+0x4D0);int selected=-1;
    for(unsigned i=0;i<list->count;i++)if(list->rows[i]==row)selected=i;
    check(!row || selected>=0);gf_retain(row);void *old=*(void **)(page+0x4C0);*(void **)(page+0x4C0)=row;if(old)gf_release(old);
    *(int *)(page+0x534)=selected;
}
static void native_groups(void *p)
{
    check(p==page);++group_calls;List *list=*(List **)(page+0x4D0);void *selected=*(void **)(page+0x4C0);
    check(!selected || *(int *)(page+0x534)>=0);*(unsigned *)(page+0x530)=list->count ? 0:UINT32_MAX;
    Row *group=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*group));check(group!=NULL);
    group->vt=gf_image+0x7023FA0;group->refs=1;++live_groups;
    void *old=*(void **)(page+0x528);*(void **)(page+0x528)=group;gf_release(old);
    for(unsigned i=0;i<list->count;i++) {
        Row *row=list->rows[i];gf_swap(&row->label,&alternate_label);row->key=999;row->selected=1;row->start=0;
    }
}
static void fixture_notify(void *p,void *descriptor)
{ check(p==page && (descriptor==(void *)(gf_image+0xAB13800) || descriptor==(void *)(gf_image+0xAB13400) || descriptor==(void *)(gf_image+0xAB13480)));++notifications; }
static uintptr_t fixture_address(unsigned rva)
{
    switch(rva) {
    case 0x441840:return (uintptr_t)final_release;
    case 0x4D530C0:return (uintptr_t)native_create;
    case 0x4EB450:return (uintptr_t)native_count;
    case 0x4DAC00:return (uintptr_t)native_get;
    case 0x30B3B70:return (uintptr_t)native_model;
    case 0x30B8630:return (uintptr_t)native_insert;
    case 0x4D6E250:return (uintptr_t)native_collection;
    case 0x4D70F20:return (uintptr_t)native_selection;
    case 0x4D94D10:return (uintptr_t)native_select;
    case 0x4D8EEB0:return (uintptr_t)native_groups;
    case 0x40F15F0:return (uintptr_t)native_clone;
    case 0x3088A40:return (uintptr_t)native_action_owner;
    case 0x30871C0:return (uintptr_t)native_action_command;
    /* Any resurrection of the stopped selector/active row-restore strategy
     * must fail this fixture, even when its mock could trivially succeed. */
    case 0x4129B30:case 0x4126EA0:case 0x453AF0:case 0x3CEFBE0:
    case 0x3D07540:case 0x4D8ED30:++forbidden_calls;ExitProcess(3);
    default:ExitProcess(2);
    }
}
void entry(void)
{
    gf_image=UINT64_C(0x140000000);*(uintptr_t *)page=gf_image+0x7043360;*(uint32_t *)(page+8)=1;
    /* Writable fixture metadata only; native code is mocked via ADDRESS while
     * the actual clone/command/backup/cleanup implementation executes. */
    void *tables[5];uintptr_t table_rvas[]={0x6E20000,0x6E40000,0x7030000,0xA880000,0x7060000};
    for(unsigned i=0;i<5;i++) {
        tables[i]=VirtualAlloc((void *)(gf_image+table_rvas[i]),0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        check(tables[i]==(void *)(gf_image+table_rvas[i]));
    }
    *(uintptr_t *)(gf_image+0x6E4A250)=gf_image+0x40F15F0;
    *(uintptr_t *)(gf_image+0x6E25390)=gf_image+0x4122EE0;
    uintptr_t action_methods[]={0x4DA0290,0x4DA0290,0x4DA2650,0x4DA6570,0x4311C0};
    for(unsigned i=0;i<5;i++)*(uintptr_t *)(gf_image+0x703D4A0+i*8)=gf_image+action_methods[i];
    /* Complete empty popup registry for the real worker's selection observer;
     * an unreadable registry correctly refuses work rather than meaning absent. */
    uintptr_t singleton[2]={0},service[0x150/8]={0},registry[0xA8/8]={0},head[2]={0},buckets[2]={0};
    singleton[1]=(uintptr_t)service;service[0]=gf_image+0x6E100A0;
    service[0xE8/8]=(uintptr_t)delivery_slots;service[0x148/8]=(uintptr_t)registry;
    registry[0x58/8]=(uintptr_t)head;registry[0x68/8]=(uintptr_t)buckets;
    registry[0x70/8]=registry[0x78/8]=(uintptr_t)(buckets+2);
    buckets[0]=buckets[1]=(uintptr_t)head;
    *(uintptr_t *)(gf_image+0xA882A18)=(uintptr_t)singleton;
    backing_data=gf_image+0x6C94A30;backing=(Source){.vt=gf_image+0x6E4A1D8,.refs=1,.data=&backing_data};
    page[0x3E1]=1;
    separator=(Row){.vt=gf_image+0x6C2CE28,.refs=1};
    label=(Row){.vt=gf_image+0x6E25248,.refs=1};alternate_label=label;
    Row *original_groups=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*original_groups));check(original_groups!=NULL);
    original_groups->vt=gf_image+0x7023FA0;original_groups->refs=1;++live_groups;
    *(void **)(page+0x4C8)=&separator;*(void **)(page+0x528)=original_groups;*(void **)(page+0x508)=&control;
    *(int *)(page+0x530)=1;
    List *source=list_new();*(void **)(page+0x4D0)=source;
    for(unsigned i=0;i<3;i++) {
        Row *r=HeapAlloc(GetProcessHeap(),0,sizeof(*r));check(r!=NULL);
        *r=(Row){.vt=gf_image+0x6E25248,.refs=1,.model=i==1 ? 777:3176,.source=&backing,.index=i,
            .label=&label,.command=command_new(),.key=42,.selected=0,.start=1};gf_retain(&label);++live_rows;
        native_insert(source,i,r);gf_release(r);
    }
    native_select(page,source->rows[1]);
    /* Live selector hover can differ from the VM-selected command record. */
    *(int32_t *)(page+0x534)=2;
    AccountView a={.active=1,.ready=1,.generation=1,.updated=100};a.session[0]=1;a.room[0]=2;memset(a.account,'a',64);
    a.snapshot=(AccountSnapshot){.schema=1,.revision=2,.level=1,.xp_per_level=1000};memcpy(a.snapshot.account,a.account,65);strcpy(a.snapshot.name,"Server");
    GaragePresentation *p=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*p));check(p!=NULL);
    p->ready=1;p->count=1;p->generation=1;p->revision=2;p->deadline=2000;
    memcpy(p->account,a.account,65);memcpy(p->session,a.session,16);memcpy(p->room,a.room,16);p->cars[0].id[15]=1;p->cars[0].model=3176;
    GarageFilter *f=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*f));check(f!=NULL);
    check(garage_filter_apply(f,&gf_api,page,p,&a,100));
    check(f->count==1 && *(void **)(page+0x4C0)==source->rows[0] && notifications==1 && group_calls==1);
    unsigned after_apply=notifications,after_selects=select_calls,after_groups=group_calls;
    void *filtered_groups=*(void **)(page+0x528),*filtered_selection=*(void **)(page+0x4C0);
    struct GarageNativeBackup *first_backup=gf_backup;
    for(unsigned i=0;i<10;i++)check(!garage_filter_clear(f,&gf_api));
    /* Registry absence cannot authorize restoring a still-active page. */
    registry_page=0;check(gf_page_attachment(page)==1 && !garage_filter_clear(f,&gf_api));
    /* Clearing the native flag alone is also insufficient while registered. */
    page[0x3E1]=0;registry_page=1;
    check(!gf_page_valid(page) && gf_page_attachment(page)==1 && !garage_filter_clear(f,&gf_api));
    registry_page=-1;check(gf_page_attachment(page)==-1 && !garage_filter_clear(f,&gf_api));
    check(notifications==after_apply && select_calls==after_selects && group_calls==after_groups);
    check(*(void **)(page+0x4D0)==f->display && *(void **)(page+0x528)==filtered_groups);
    check(*(void **)(page+0x4C0)==filtered_selection && gf_backup==first_backup);
    registry_page=0;*(void **)(page+0x508)=NULL;check(gf_page_attachment(page)==0);
    check(garage_filter_clear(f,&gf_api));check(*(void **)(page+0x4D0)==source && *(void **)(page+0x4C0)==source->rows[1]);
    check(notifications==after_apply && group_calls==1 && live_lists==1 && live_rows==3 && live_groups==1 && *(uint32_t *)(page+8)==1);
    check(*(void **)(page+0x528)==original_groups && *(int *)(page+0x530)==1);
    check(source->rows[0]->label==&label && source->rows[0]->key==42 && source->rows[0]->start && !source->rows[0]->selected);
    *(void **)(page+0x508)=&control;page[0x3E1]=1;registry_page=1;
    owner=0;check(!garage_filter_apply(f,&gf_api,page,p,&a,100));owner=1;
    p->count=0;check(garage_filter_apply(f,&gf_api,page,p,&a,100) && !*(void **)(page+0x4C0));
    p->count=1;check(garage_filter_apply(f,&gf_api,page,p,&a,100));
    /* Expiry must preserve the FIRST backup, including row labels/groups,
     * without visiting active selector restoration on the way to empty. */
    struct GarageNativeBackup *backup=gf_backup;
    unsigned before_expiry_notifications=notifications;
    check(garage_filter_withhold(f,&gf_api,page));
    check(gf_backup==backup && f->original==source && !f->count && !f->missing);
    check(f->selection==source->rows[1] && !*(void **)(page+0x4C0));
    check(notifications==before_expiry_notifications+1 && !((List *)f->display)->count);
    /* Recover from empty using a DIFFERENT model; capture each native row's
     * first metadata exactly once across all refreshes. */
    p->cars[0].model=777;p->cars[0].id[15]=2;
    check(garage_filter_apply(f,&gf_api,page,p,&a,100));
    check(f->count==1 && f->rows[0]==source->rows[1] && gf_backup==backup && gf_backup->count==2);
    p->cars[0].model=3176;p->cars[0].id[15]=3;
    check(garage_filter_apply(f,&gf_api,page,p,&a,100));
    check(gf_backup->count==2 && f->instances[0].id[15]==3);
    unsigned prior_selects=select_calls,prior_notifies=notifications;
    registry_page=0;page[0x3E1]=0;*(void **)(page+0x508)=NULL;
    check(garage_filter_clear(f,&gf_api) && prior_selects==select_calls && prior_notifies==notifications);
    check(*(void **)(page+0x4D0)==source && *(void **)(page+0x4C0)==source->rows[1] && *(void **)(page+0x528)==original_groups);
    check(source->rows[0]->label==&label && source->rows[0]->key==42 && !gf_backup);
    check(source->rows[1]->label==&label && source->rows[1]->key==42);
    *(void **)(page+0x508)=&control;page[0x3E1]=1;registry_page=1;
    /* Real worker sequence: inventory expiry, inventory recovery, host exit
     * while My Cars remains open, repeated pending work, then detachment. */
    filter=f;shared=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*shared));
    input=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*input));
    mutex=CreateMutexW(NULL,FALSE,NULL);check(shared && input && mutex);
    shared->magic=GARAGE_FILTER_MAGIC;shared->bytes=sizeof(*shared);shared->enabled=1;
    shared->heartbeat=GetTickCount64();shared->account=a;shared->account.updated=shared->heartbeat;
    shared->view=*p;shared->view.deadline=shared->heartbeat+2000;
    /* Actual owner invoke withholds once while required catalogue work is
     * pending, never restores native rows, then commits one complete list. */
    fixture_catalogue_ready=0;unsigned pending_group_start=group_calls;
    projection_work();check(shared->status==GARAGE_FILTER_WAITING && !shared->error && !f->count && !shared->selected_model);
    check(f->original==source && !*(void **)(page+0x4C0) && shared->applies==1 && group_calls==pending_group_start+1);
    for(unsigned i=0;i<5;i++)projection_work();
    check(shared->applies==1 && group_calls==pending_group_start+1 && !shared->selected_model && f->original==source);
    fixture_catalogue_ready=1;
    projection_work();check(shared->status==GARAGE_FILTER_APPLIED && f->count==1 && !shared->error);
    check(shared->selected_instance[15]==3 && shared->applies==2 && group_calls==pending_group_start+2);
    for(unsigned i=0;i<5;i++)projection_work();
    check(shared->applies==2 && group_calls==pending_group_start+2 && shared->perf_page_projections==2);
    shared->view.deadline=GetTickCount64();projection_work();
    check(shared->status==GARAGE_FILTER_WITHHELD && !shared->selected_model && !f->count);
    shared->view.deadline=GetTickCount64()+2000;projection_work();
    check(shared->status==GARAGE_FILTER_APPLIED && f->count==1);
    registry_page=0;page[0x3E1]=0;*(void **)(page+0x508)=NULL;projection_work();
    check(shared->status==GARAGE_FILTER_WAITING && shared->restores==1 && !f->page && !gf_backup);
    registry_page=1;page[0x3E1]=1;*(void **)(page+0x508)=&control;projection_work();
    check(shared->status==GARAGE_FILTER_APPLIED && f->count==1 && f->original==source);
    shared->heartbeat=0;projection_work();
    check(shared->status==GARAGE_FILTER_CLEANUP_PENDING && !shared->error && !f->count);
    check(!shared->selected_model && gf_backup && shared->restores==1);
    unsigned pending_notifications=notifications,pending_selects=select_calls;
    for(unsigned i=0;i<10;i++)projection_work();
    check(shared->status==GARAGE_FILTER_CLEANUP_PENDING && notifications==pending_notifications && select_calls==pending_selects);
    /* Inconsistent lifecycle observations must remain pending, even when
     * visual controls have already disappeared. Neither signal alone suffices. */
    registry_page=0;projection_work();
    check(shared->status==GARAGE_FILTER_CLEANUP_PENDING && gf_backup && f->page);
    registry_page=1;page[0x3E1]=0;*(void **)(page+0x508)=NULL;projection_work();
    check(shared->status==GARAGE_FILTER_CLEANUP_PENDING && gf_backup && f->page);
    check(notifications==pending_notifications && select_calls==pending_selects);
    registry_page=-1;projection_work();
    check(shared->status==GARAGE_FILTER_ERROR && shared->error==3 && gf_backup);
    check(notifications==pending_notifications && select_calls==pending_selects);
    registry_page=0;*(void **)(page+0x508)=NULL;projection_work();
    check(shared->status==GARAGE_FILTER_STOPPED && !shared->error && shared->restores==2 && !f->page && !gf_backup);
    check(notifications==pending_notifications && select_calls==pending_selects && !forbidden_calls);
    check(*(void **)(page+0x4D0)==source && *(void **)(page+0x528)==original_groups && *(void **)(page+0x4C0)==source->rows[1]);
    CloseHandle(mutex);mutex=NULL;HeapFree(GetProcessHeap(),0,shared);HeapFree(GetProcessHeap(),0,input);shared=input=NULL;filter=NULL;
    *(void **)(page+0x508)=&control;page[0x3E1]=1;registry_page=1;
    /* Run actual clone and native-command construction against ABI mocks. A
     * missing command is the observed live failure; a shared command would
     * capture the original row and must also fail these identity assertions. */
    Row *template=source->rows[1];
    for(unsigned failure=0;failure<6;failure++) {
        Command *original=template->command;void *copy=NULL;
        fail_owner_factory=failure==0;fail_command_factory=failure==1;wrong_factory_result=failure==2;
        if(failure==3)original->length=129;
        if(failure==4)*(uintptr_t *)(gf_image+0x6E4A250)=0;
        clone_guard_enabled=failure!=5;
        check(!gf_clone(page,template,&copy) && !copy);
        check(live_rows==3 && live_commands==3 && !live_action_owners && backing.refs==1);
        gf_finished(page);check(!gf_clones && !gf_backup);
        original->length=3;*(uintptr_t *)(gf_image+0x6E4A250)=gf_image+0x40F15F0;
        fail_owner_factory=fail_command_factory=wrong_factory_result=0;clone_guard_enabled=1;
    }
    p->count=3;
    p->cars[0].model=3176;p->cars[0].id[15]=2;
    p->cars[1].model=777;p->cars[1].id[15]=4;
    p->cars[2].model=777;p->cars[2].id[15]=6;
    check(garage_filter_apply(f,&gf_api,page,p,&a,100));
    check(f->count==3 && !f->missing && f->rows[0]==source->rows[0] && f->rows[1]==template);
    Row *copy=f->rows[2];Command *copy_command=copy->command;
    check(copy!=template && copy_command && copy_command!=template->command && copy_command->owner);
    check(copy_command->owner->page==page && copy_command->owner->row==copy);
    check(gf_clones && gf_clones->count==1 && backing.refs==2 && live_commands==4 && live_action_owners==1);
    native_select(copy_command->owner->page,copy_command->owner->row);
    check(*(void **)(page+0x4C0)==copy && f->instances[2].id[15]==6);
    unsigned prior_factories=clone_factories;
    check(garage_filter_apply(f,&gf_api,page,p,&a,100) && clone_factories==prior_factories && f->rows[2]==copy);
    memmove(p->cars+1,p->cars,3*sizeof(*p->cars));p->cars[0].model=777;p->cars[0].id[15]=1;p->count=4;
    check(garage_filter_apply(f,&gf_api,page,p,&a,100));
    check(f->count==4 && f->rows[1]==template && f->instances[1].id[15]==4);
    check(f->rows[3]==copy && f->instances[3].id[15]==6 && f->instances[2].id[15]==1 && f->rows[2]!=copy);
    check(backing.refs==3 && live_action_owners==2);
    /* Preparation fails after another clone was made. Preserve the committed
     * display, then drain both committed and uncommitted recovery references. */
    p->cars[4]=p->cars[3];p->cars[4].id[15]=8;p->count=5;fail_insert=1;
    void *prior_display=f->display;
    check(!garage_filter_apply(f,&gf_api,page,p,&a,100) && f->display==prior_display && f->count==4);
    fail_insert=0;check(backing.refs==4 && gf_clones->count==3 && live_action_owners==3);
    check(garage_filter_withhold(f,&gf_api,page) && !f->count && backing.refs==4);
    check(!garage_filter_clear(f,&gf_api));
    page[0x3E1]=0;registry_page=0;*(void **)(page+0x508)=NULL;
    check(garage_filter_clear(f,&gf_api) && !gf_clones && !gf_backup && backing.refs==1);
    check(live_rows==3 && live_lists==1 && live_commands==3 && !live_action_owners && live_groups==1);
    *(void **)(page+0x508)=&control;page[0x3E1]=1;registry_page=1;
    check(garage_filter_apply(f,&gf_api,page,p,&a,100) && f->count==5 && backing.refs==4);
    page[0x3E1]=0;registry_page=0;*(void **)(page+0x508)=NULL;
    check(garage_filter_clear(f,&gf_api) && backing.refs==1 && !gf_clones && !gf_backup);
    *(void **)(page+0x508)=&control;
    native_select(page,NULL);gf_release(source);gf_release(original_groups);check(!live_lists && !live_rows && !live_groups);
    check(label.refs==1 && alternate_label.refs==1 && !live_commands && !live_action_owners);
    for(unsigned i=0;i<5;i++)check(VirtualFree(tables[i],0,MEM_RELEASE));
    HeapFree(GetProcessHeap(),0,f);HeapFree(GetProcessHeap(),0,p);
    puts("garage native worker: independent clone commands, ABI captures, source pins, stable instance refresh, factory/append failure, withholding/reopen, lifecycle and balanced references PASS");fflush(NULL);ExitProcess(0);
}
