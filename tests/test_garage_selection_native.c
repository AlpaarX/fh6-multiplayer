#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "accounts/account_bar_locator.h"
#include "accounts/garage_filter.h"
#include "accounts/garage_filter_shared.h"
/* Execute the production observer in its Windows ABI. Only native callees are
 * fixture stubs, reached through a sparse image owned by this executable.
 * Exact game identity/code guards are a separate, live-verified boundary. */
static uintptr_t gf_image;
static GarageFilterShared storage,*shared=&storage,*input=&storage;
static GarageFilter filter_storage,*filter=&filter_storage;
static HANDLE mutex;
static volatile LONG retired;
static unsigned owner=1,delegates,destroys;
static unsigned option_guard=1,option_allocated,option_destroyed,label_lookups,label_retains,label_releases;
static int option_alloc_fail,label_unavailable;
static void label_release(void *);
static int gf_context(void) { return owner; }
static int gf_word(void *unused,uintptr_t at,uint64_t *out)
{ (void)unused;SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),(void *)at,out,8,&got) && got==8; }
static void gf_retain(void *p) { if(p)++*(uint32_t *)((char *)p+8); }
static void gf_release(void *p)
{
    if(p && !--*(uint32_t *)((char *)p+8) && *(uintptr_t *)p==gf_image+0x6E285E8) {
        label_release(*(void **)((char *)p+0x50));label_release(*(void **)((char *)p+0x58));
        ++option_destroyed;HeapFree(GetProcessHeap(),0,p);
    }
}
static int gf_model(void *p,uint32_t *out)
{ *out=*(uint32_t *)((char *)p+12);return *out!=0; }
#define GARAGE_FILTER_ADDRESS(rva) (gf_image+(rva))
#define GARAGE_POPUP_OPTIONS_GUARD() (option_guard)
#include "accounts/garage_selection_native.h"
typedef struct { uintptr_t table;void *page,*popup,*row; } Function;
typedef struct { uintptr_t table;unsigned char fields[0x50]; } Wrapper;
typedef struct { void *next,*previous;unsigned char fields[0x40];void *function; } Node;
_Static_assert(offsetof(Node,function)==0x50,"captured callback node ABI");
static unsigned char popup[0x560],page[0x5A0],choice[0x50],row[0x90];
static Node head,node;
static Wrapper primary,selection,selection_inner;
static Function first,second;
static unsigned char options[0x60];static void *option_items[32];static unsigned option_count;
static uintptr_t option_property;
static struct { uintptr_t *table;uint32_t refs; } display_label;
static uintptr_t label_table[8];
static void check_at(int yes,unsigned line)
{ if(!yes) { printf("garage selection fixture failed line=%u\n",line);ExitProcess(2); } }
#define check(v) check_at(!!(v),__LINE__)
static void *native_copy(void *source,void *destination)
{ memcpy(destination,source,sizeof(Function));*(uintptr_t *)destination=gf_image+0x704EC98;return destination; }
static void native_destroy(void *function,unsigned char free_memory)
{ ++destroys;if(free_memory)HeapFree(GetProcessHeap(),0,function); }
static void native_delegate(void *function)
{ Function *f=function;check(f->page==page && f->popup==popup && f->row==row);++delegates; }
static void *native_choice(void *p) { check(p==popup);return choice; }
static void *native_type(unsigned zero) { check(!zero);return choice+8; }
static unsigned char native_is_type(void *p,void *type)
{ return p==choice && type==choice+8; }
static void label_retain(void *p)
{ check(p==&display_label);++display_label.refs;++label_retains; }
static void label_release(void *p)
{ check(p==&display_label && display_label.refs);--display_label.refs;++label_releases; }
static void **native_label(void **out,void *space,uint32_t hash)
{
    check(space==(void *)(gf_image+0x68F9E60) && hash==0xD603515E);++label_lookups;
    *out=label_unavailable ? NULL:&display_label;if(*out)label_retain(*out);return out;
}
static void *native_option_alloc(size_t bytes,void *type)
{
    check(bytes==0x60 && type==choice+8);if(option_alloc_fail)return NULL;
    void *p=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,bytes);check(p!=NULL);++option_allocated;return p;
}
static void *native_option_ctor(void *item,uint32_t value,void **label,const char *text,unsigned char custom,void **description)
{
    check(!value && label && *label==&display_label && text==(const char *)(gf_image+0x651D2B0) && !custom && !*description);
    *(uintptr_t *)item=gf_image+0x6E285E8;*(uint32_t *)((char *)item+8)=1;
    *(uint32_t *)((char *)item+0x48)=value;
    /* The captured initializer boxes title and fallback description separately,
     * retaining the caller's IDisplayString once for each box. */
    *(void **)((char *)item+0x50)=*(void **)((char *)item+0x58)=*label;
    label_retain(*label);label_retain(*label);return item;
}
static void **native_options(void *p,void **out,void *property)
{ check(p==popup && property==&option_property);*out=options;gf_retain(options);return out; }
static uint32_t native_option_count(void *interface)
{ check(interface==options+0x28);return option_count; }
static void **native_option_get(void *interface,void **out,uint32_t index)
{ check(interface==options+0x28 && index<option_count);*out=option_items[index];gf_retain(*out);return out; }
static void native_option_insert(void *collection,uint32_t index,void *item)
{
    check(collection==options && !index && option_count<32);
    for(unsigned i=option_count;i;i--)option_items[i]=option_items[i-1];
    option_items[0]=item;++option_count;gf_retain(item);
    /* Force synchronous notification reentry through BOTH real observer paths.
     * Neither observer nor delegated native action may run during insertion. */
    uint64_t serial=shared->committed.serial;unsigned dispatched=delegates;
    gs_action(&first);gs_action(&second);
    check(shared->committed.serial==serial && delegates==dispatched);
}
static void trampoline(unsigned rva,void *target)
{
    unsigned char *at=(void *)(gf_image+rva);
    check(VirtualAlloc((void *)((uintptr_t)at&~(uintptr_t)4095),4096,MEM_COMMIT,PAGE_EXECUTE_READWRITE)!=NULL);
    /* movabs rax,target; jmp rax. No user/game process is opened or modified. */
    unsigned char jump[]={0x48,0xB8,0,0,0,0,0,0,0,0,0xFF,0xE0};
    memcpy(jump+2,&target,8);memcpy(at,jump,sizeof(jump));FlushInstructionCache(GetCurrentProcess(),at,sizeof(jump));
}
static void current(void)
{
    uint64_t now=GetTickCount64();shared->heartbeat=now;shared->account.updated=now;shared->view.deadline=now+2000;
}
static void wire_popup(void)
{
    memset(popup,0,sizeof(popup));memset(page,0,sizeof(page));memset(row,0,sizeof(row));
    *(uintptr_t *)popup=gf_image+0x70EAF38;*(uint32_t *)(popup+8)=1;popup[0x3E1]=1;
    *(uintptr_t *)page=gf_image+0x7043360;*(uint32_t *)(page+8)=1;
    *(uintptr_t *)row=gf_image+0x6E25248;*(uint32_t *)(row+8)=1;*(uint32_t *)(row+12)=4147;
    first=second=(Function){gf_image+0x704EC98,page,popup,row};
    primary=(Wrapper){.table=gf_image+0x70DC058};*(void **)((char *)&primary+0x40)=&first;*(void **)((char *)&primary+0x50)=popup;
    selection=(Wrapper){.table=gf_image+0x70DBFB0};*(void **)((char *)&selection+8)=popup;
    *(void **)((char *)&selection+0x48)=&selection_inner;
    selection_inner=(Wrapper){.table=gf_image+0x70DC090};
    *(void **)((char *)&selection_inner+0x40)=&second;*(void **)((char *)&selection_inner+0x50)=popup;
    head=(Node){.next=&node,.previous=&node};node=(Node){.next=&head,.previous=&head,.function=&primary};
    *(void **)(popup+0x2C8)=&head;*(uint64_t *)(popup+0x2D0)=1;
    *(void **)(popup+0x468)=&selection;
    filter->page=page;filter->count=1;filter->rows[0]=row;
    filter->instances[0].model=4147;memset(filter->instances[0].id,0x22,16);
    gs_popup=popup;gs_page=page;gf_retain(popup);gf_retain(page);gs_ticket=account_view_ticket(&shared->account);
}
static void invoke(Function *function)
{ ((void (*)(void *))((uintptr_t *)function->table)[2])(function); }
void entry(void)
{
    gf_image=(uintptr_t)VirtualAlloc(NULL,0xB3C0000,MEM_RESERVE,PAGE_NOACCESS);check(gf_image!=0);
    trampoline(0x4DCE1B0,native_copy);trampoline(0x448A30,native_destroy);
    trampoline(0x4DCFF10,native_delegate);trampoline(0x50DBE50,native_choice);
    trampoline(0x414FA70,native_type);trampoline(0x3C67410,native_is_type);
    trampoline(0x1821800,native_label);trampoline(0x3C4FA00,native_option_alloc);
    trampoline(0x4147630,native_option_ctor);trampoline(0x3CEFBE0,native_options);
    trampoline(0x4EB450,native_option_count);trampoline(0x4DAC00,native_option_get);
    trampoline(0x9A9C70,native_option_insert);
    check(VirtualAlloc((void *)((gf_image+0xAAFE038)&~(uintptr_t)4095),4096,MEM_COMMIT,PAGE_READWRITE)!=NULL);
    option_property=gf_image+0x6D8B710;*(void **)(gf_image+0xAAFE038)=&option_property;
    label_table[2]=(uintptr_t)label_retain;label_table[3]=(uintptr_t)label_release;display_label.table=label_table;
    *(uintptr_t *)options=gf_image+0x64B74E0;*(uint32_t *)(options+8)=1;
    *(uintptr_t *)(options+0x28)=gf_image+0x64B7560;
    check(VirtualAlloc((void *)((gf_image+0x704EC98)&~(uintptr_t)4095),4096,MEM_COMMIT,PAGE_READWRITE)!=NULL);
    uintptr_t *original=(void *)(gf_image+0x704EC98);
    original[0]=original[1]=gf_image+0x4DCE1B0;original[2]=gf_image+0x4DCFF10;original[4]=gf_image+0x448A30;
    memcpy(gs_shadow+1,original,6*sizeof(uintptr_t));
    gs_shadow[1]=gs_shadow[2]=(uintptr_t)gs_copy;gs_shadow[3]=(uintptr_t)gs_action;gs_shadow[5]=(uintptr_t)gs_destroy;
    mutex=CreateMutexW(NULL,FALSE,NULL);check(mutex!=NULL);
    shared->magic=GARAGE_FILTER_MAGIC;shared->bytes=sizeof(*shared);shared->enabled=1;
    shared->account=(AccountView){.active=1,.ready=1,.generation=7};
    memset(shared->account.account,'a',64);memset(shared->account.session,1,16);memset(shared->account.room,2,16);
    shared->account.snapshot=(AccountSnapshot){.schema=1,.revision=9,.level=1,.xp_per_level=1000};
    memcpy(shared->account.snapshot.account,shared->account.account,65);strcpy(shared->account.snapshot.name,"Fixture");
    shared->view=(GaragePresentation){.ready=1,.count=1,.generation=7,.revision=9};
    memcpy(shared->view.account,shared->account.account,65);memcpy(shared->view.session,shared->account.session,16);
    memcpy(shared->view.room,shared->account.room,16);shared->view.cars[0].model=4147;memset(shared->view.cars[0].id,0x22,16);
    current();wire_popup();
    /* A late invalid callback must prevent partial hook installation. */
    *(void **)((char *)&selection_inner+0x50)=page;
    check(gs_bindings(0)==-1 && !gs_hooks && first.table==gf_image+0x704EC98);
    *(void **)((char *)&selection_inner+0x50)=popup;
    check(gs_bindings(0)==2 && gs_hooks==2);check(!shared->committed.serial); /* Hover/attachment isn't consent. */
    *(uint32_t *)(choice+0x48)=9;invoke(&first);
    check(delegates==1 && !shared->committed.serial); /* Non-load/cancel dispatch remains stock. */
    *(uint32_t *)(choice+0x48)=0;
    shared->enabled=0;invoke(&first);check(delegates==2 && !shared->committed.serial);shared->enabled=1;
    shared->account.generation++;invoke(&first);check(!shared->committed.serial);shared->account.generation--;
    shared->account.session[0]++;invoke(&first);check(!shared->committed.serial);shared->account.session[0]--;
    shared->view.deadline=GetTickCount64();invoke(&first);check(!shared->committed.serial);current();
    shared->view.cars[0].id[0]++;invoke(&first);check(!shared->committed.serial);shared->view.cars[0].id[0]--;
    owner=0;invoke(&first);check(!shared->committed.serial);owner=1;
    retired=1;invoke(&first);check(!shared->committed.serial);retired=0;
    invoke(&second);check(shared->committed.serial==1 && shared->committed.model==4147);
    check(auth_equal(shared->committed.instance,filter->instances[0].id,16) &&
          shared->committed.generation==7 && shared->committed.revision==9);
    /* Real callback copies remain shadowed; retirement waits for an escaped
     * copy before releasing the retained popup and page. */
    Function copied,moved;
    check(((void *(*)(void *,void *))((uintptr_t *)first.table)[0])(&first,&copied)==&copied && gs_hooks==3);
    check(((void *(*)(void *,void *))((uintptr_t *)copied.table)[1])(&copied,&moved)==&moved && gs_hooks==4);
    ((void (*)(void *,unsigned char))((uintptr_t *)copied.table)[4])(&copied,0);check(gs_hooks==3);
    check(!gs_retire() && gs_hooks==1 && gs_popup==popup && *(uint32_t *)(popup+8)==2);
    shared->enabled=0;uint64_t serial=shared->committed.serial;unsigned prior=delegates;
    invoke(&moved);check(delegates==prior+1 && shared->committed.serial==serial);
    ((void (*)(void *,unsigned char))((uintptr_t *)moved.table)[4])(&moved,0);
    check(gs_retire() && !gs_hooks && !gs_popup && !gs_page && destroys==2);
    check(*(uint32_t *)(popup+8)==1 && *(uint32_t *)(page+8)==1);
    /* A popup captured under the old session cannot publish after reconnect. */
    shared->enabled=1;current();wire_popup();check(gs_bindings(0)==2);
    shared->account.generation++;shared->view.generation++;
    shared->account.session[0]++;shared->view.session[0]++;
    invoke(&first);check(shared->committed.serial==serial);
    check(gs_retire() && !gs_hooks);
    /* The proven Options edit only adds enum0. No active index or selected
     * item setters are mapped in this fixture; accidental calls fail closed. */
    current();wire_popup();check(gs_bindings(0)==2);
    *(uint32_t *)(choice+0x48)=6; /* Existing favorite selection must survive. */
    option_guard=0;check(gpo_get_in_car(popup)==-1 && !label_lookups);option_guard=1;
    owner=0;check(gpo_get_in_car(popup)==-1 && !label_lookups);owner=1;
    popup[0x3E1]=0;check(gpo_get_in_car(popup)==-1 && !label_lookups);popup[0x3E1]=1;
    option_property++;check(gpo_get_in_car(popup)==-1 && !label_lookups);option_property--;
    label_unavailable=1;check(gpo_get_in_car(popup)==-1 && !display_label.refs);label_unavailable=0;
    option_alloc_fail=1;check(gpo_get_in_car(popup)==-1 && !display_label.refs);option_alloc_fail=0;
    check(*(uint32_t *)(options+8)==1 && !option_allocated && !gpo_programmatic && !gpo_busy);
    unsigned before_dispatch=delegates;uint64_t before_commit=shared->committed.serial;
    check(gpo_get_in_car(popup)==1 && option_count==1 && gpo_insertions==1);
    check(option_allocated==1 && !option_destroyed && display_label.refs==2);
    check(*(uint32_t *)(options+8)==1 && *(uint32_t *)(choice+0x48)==6 &&
          shared->committed.serial==before_commit && delegates==before_dispatch && !gpo_programmatic && !gpo_busy);
    unsigned looked_up=label_lookups;
    check(gpo_get_in_car(popup)==0 && gpo_insertions==1 && label_lookups==looked_up && option_count==1);
    gf_release(option_items[0]);option_items[0]=NULL;option_count=0;
    check(option_destroyed==1 && !display_label.refs && label_retains==label_releases);
    unsigned char existing[32][0x50]={0};
    for(unsigned i=0;i<32;i++) {
        *(uintptr_t *)existing[i]=gf_image+0x6E285E8;*(uint32_t *)(existing[i]+8)=1;
        *(uint32_t *)(existing[i]+0x48)=i+1;option_items[i]=existing[i];
    }
    option_count=32;check(gpo_get_in_car(popup)==-1 && label_lookups==looked_up && option_count==32);
    for(unsigned i=0;i<32;i++)check(*(uint32_t *)(existing[i]+8)==1);
    option_count=1;*(uintptr_t *)existing[0]=gf_image+0x6E25248;
    check(gpo_get_in_car(popup)==-1 && label_lookups==looked_up && *(uint32_t *)(existing[0]+8)==1);
    option_count=0;check(gs_retire() && !gs_hooks);
    CloseHandle(mutex);VirtualFree((void *)gf_image,0,MEM_RELEASE);
    puts("garage selection native fixture PASS: commit binding, copies, retirement and popup Options ownership/reentry");ExitProcess(0);
}
