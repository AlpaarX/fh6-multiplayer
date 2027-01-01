#pragma once
/* Supported-build AVUI adapter. All pointer access and all calls are confined
 * to the serialized native UI owner thread. Only page presentation fields move. */
#include "accounts/garage_filter.h"
#include "accounts/account_bar_locator.h"
static uintptr_t gf_image;
#ifndef GARAGE_FILTER_ADDRESS
#define GARAGE_FILTER_ADDRESS(rva) (gf_image+(rva))
#endif
static int gf_word(void *context,uintptr_t at,uint64_t *out)
{ (void)context;SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),(void *)at,out,8,&got) && got==8; }
static int gf_context(void)
{
#ifdef GARAGE_FILTER_CONTEXT
    return GARAGE_FILTER_CONTEXT();
#else
    DWORD owner=0;SIZE_T got=0;
    if(!ReadProcessMemory(GetCurrentProcess(),(void *)(gf_image+0xA96EEAC),&owner,4,&got) || got!=4 || GetCurrentThreadId()!=owner)return 0;
    return ((unsigned char (*)(void))(GARAGE_FILTER_ADDRESS(0x3D3CFE0)))() &&
        ((void *(*)(unsigned))(GARAGE_FILTER_ADDRESS(0x3C60150)))(1)==
        ((void *(*)(void))(GARAGE_FILTER_ADDRESS(0x3D354D0)))();
#endif
}
static void gf_retain(void *p) { if(p)++*(uint32_t *)((char *)p+8); }
static void gf_release(void *p)
{ if(p && !--*(uint32_t *)((char *)p+8))((void (*)(void *))(GARAGE_FILTER_ADDRESS(0x441840)))(p); }
static int gf_page_valid(void *page)
{
    if(!page || *(uintptr_t *)page!=gf_image+0x7043360 || !*((unsigned char *)page+0x3E1))return 0;
    void *list=*(void **)((char *)page+0x4D0),*groups=*(void **)((char *)page+0x528),*separator=*(void **)((char *)page+0x4C8);
    return list && *(uintptr_t *)list==gf_image+0x7031DB0 && groups && *(uintptr_t *)groups==gf_image+0x7023FA0 &&
        separator && *(uintptr_t *)separator==gf_image+0x6C2CE28 && *(void **)((char *)page+0x508);
}
static int gf_collection(void *page,void **out)
{ ((void **(*)(void **,void *,void *))(GARAGE_FILTER_ADDRESS(0x4D6E250)))(out,(void *)(gf_image+0xAB13800),page);return *out!=NULL; }
static int gf_selection(void *page,void **out)
{ ((void **(*)(void **,void *,void *))(GARAGE_FILTER_ADDRESS(0x4D70F20)))(out,(void *)(gf_image+0xAB13980),page);return 1; }
static int gf_create(void **out)
{ ((void **(*)(void **))(GARAGE_FILTER_ADDRESS(0x4D530C0)))(out);return *out && *(uintptr_t *)*out==gf_image+0x7031DB0; }
static int gf_count(void *p,uint32_t *out)
{
    if(!p || *(uintptr_t *)p!=gf_image+0x7031DB0 || *(uintptr_t *)((char *)p+0x28)!=gf_image+0x7031E30)return 0;
    *out=((uint32_t (*)(void *))(GARAGE_FILTER_ADDRESS(0x4EB450)))((char *)p+0x28);return *out<=GARAGE_LIMIT;
}
static int gf_get(void *p,uint32_t index,void **out)
{
    uint32_t count=0;if(!gf_count(p,&count) || index>=count)return 0;
    return ((void **(*)(void *,void **,uint32_t))(GARAGE_FILTER_ADDRESS(0x4DAC00)))((char *)p+0x28,out,index)==out && *out;
}
static int gf_model(void *p,uint32_t *out)
{
    if(!p || *(uintptr_t *)p!=gf_image+0x6E25248)return 0;
    *out=((uint32_t (*)(void *,const char *))(GARAGE_FILTER_ADDRESS(0x30B3B70)))(p,(const char *)(gf_image+0x64802F8));return *out!=0;
}
static int gf_clone_guard(void)
{
#ifdef GARAGE_FILTER_CLONE_GUARD
    return GARAGE_FILTER_CLONE_GUARD();
#else
    /* Fresh supported-build captures of the natural row factory and its
     * constructor/initializer/destructor. No save/ownership API is involved. */
    static const struct { uintptr_t rva;unsigned bytes;unsigned char sha256[32]; } checks[]={
        {0x40F15F0,149,{0x7c,0xf7,0xed,0xe7,0xb5,0x6a,0xde,0xc4,0x97,0xeb,0x68,0x0b,0x54,0x6b,0x1b,0x3c,0x05,0x37,0x61,0x49,0x78,0x1d,0x30,0x26,0xa8,0x18,0x2a,0x53,0xd8,0x3f,0xe8,0x83}},
        {0x411A140,203,{0x6e,0xb1,0xcd,0x28,0x9e,0x6a,0x95,0x9d,0x75,0x90,0x77,0xf2,0xf2,0x31,0xbd,0x33,0xb5,0x7a,0xc6,0x10,0x84,0xb8,0x92,0xdd,0xa6,0x5b,0x4a,0x0d,0xe5,0xf6,0x3d,0x34}},
        {0x4122EE0,540,{0x1e,0xbe,0x1a,0x31,0xc4,0xf0,0x9f,0x1c,0x93,0x2f,0xe8,0x3a,0x01,0x80,0xd5,0xf6,0xe1,0xb5,0x76,0xd9,0x07,0x39,0x4f,0x6e,0xb7,0xd1,0xef,0x1c,0x1a,0xc2,0xc3,0x0a}},
        {0x411BC20,150,{0xf9,0x2d,0x27,0x53,0x78,0x7d,0x32,0xee,0xa6,0x99,0xec,0x76,0x18,0xd7,0xac,0x51,0x1c,0xbe,0x58,0x0a,0x2b,0x89,0x1f,0xd6,0x3d,0xe8,0x95,0xe8,0x4f,0x6f,0xde,0x08}},
        {0x3088A40,269,{0x6a,0xde,0x2a,0x57,0xb8,0xdd,0xe7,0x28,0xd2,0xfd,0x49,0x1a,0x10,0x0a,0x38,0x39,0x2e,0xdf,0xa9,0x01,0xae,0x57,0x61,0x16,0xa6,0x51,0xd7,0xcf,0xc2,0xe2,0xa2,0xec}},
        {0x30871C0,138,{0x32,0x18,0x69,0x42,0x7d,0x5a,0xe5,0xab,0x3d,0x21,0xe6,0x45,0xa7,0x3f,0x56,0x3c,0x50,0xf4,0x3b,0xa0,0xdf,0xe2,0xf3,0x81,0x2b,0x68,0x9f,0x3f,0x27,0xa5,0xf9,0x34}},
        {0x3083A40,168,{0x0b,0xdc,0xd5,0xf0,0xcb,0x98,0xc0,0x10,0x9d,0x1e,0x7a,0x11,0x5d,0x27,0x8b,0xad,0x76,0xc7,0x35,0x82,0xf1,0xf6,0x71,0xa5,0xb2,0xa0,0x12,0x38,0x17,0x05,0x50,0xe0}},
        {0x4DA0290,22,{0xb0,0x8c,0x5f,0x9f,0x26,0xdd,0x1e,0x7b,0xcc,0xe9,0xce,0x23,0xdc,0xd3,0x37,0x6e,0x46,0x19,0x28,0xd0,0x08,0xa6,0xfa,0x00,0xd2,0x9f,0xf0,0x34,0xb9,0x3d,0x6b,0x71}},
        {0x4DA2650,41,{0xa4,0x6b,0x0f,0xb4,0xff,0xaf,0x27,0xfa,0x43,0x55,0xf9,0x81,0x92,0x13,0xc6,0xe9,0xb6,0xa1,0xfe,0xe4,0x22,0x17,0x91,0x9b,0x84,0x38,0x1f,0x90,0xe5,0x7c,0xd8,0x00}}
    };
    unsigned char bytes[540],digest[32];
    for(unsigned i=0;i<sizeof(checks)/sizeof(*checks);i++) {
        SIZE_T got=0;
        if(!ReadProcessMemory(GetCurrentProcess(),(void *)(gf_image+checks[i].rva),bytes,checks[i].bytes,&got) ||
           got!=checks[i].bytes)return 0;
        auth_sha256(bytes,checks[i].bytes,digest);if(memcmp(digest,checks[i].sha256,32))return 0;
    }
    return 1;
#endif
}
static int gf_clone_command(void *page,void *template_row,void *row)
{
    void *original=*(void **)((char *)template_row+0x80);
    if(!original || *(uintptr_t *)original!=gf_image+0x6C371E0 ||
       *(uintptr_t *)((char *)original+0x48)!=gf_image+0x6C37290 ||
       *(void **)((char *)row+0x80))return 0;
    static const uintptr_t methods[]={0x4DA0290,0x4DA0290,0x4DA2650,0x4DA6570,0x4311C0};
    for(unsigned i=0;i<sizeof(methods)/sizeof(*methods);i++)
        if(*(uintptr_t *)(gf_image+0x703D4A0+i*8)!=gf_image+methods[i])return 0;
    uint64_t length=*(uint64_t *)((char *)original+0x68),capacity=*(uint64_t *)((char *)original+0x70);
    if(length>128 || capacity<length || capacity>4096)return 0;
    /* The native 4D49130 population loop installs a command capturing this
     * exact page/row pair. Sharing template+80 would invoke its original row.
     * 3088A40 consumes/copies the native inline function at +38; 30871C0
     * retains the resulting function owner through its normal property path. */
    struct {
        uintptr_t table;void *page,*row;unsigned char padding[0x20];void *function;
    } callback={.table=gf_image+0x703D4A0,.page=page,.row=row};
    callback.function=&callback;
    void *owner=NULL,*command=NULL;
    void **owner_result=((void **(*)(void **,void *))(GARAGE_FILTER_ADDRESS(0x3088A40)))(&owner,&callback);
    if(owner_result!=&owner || !owner || *(uintptr_t *)owner!=gf_image+0x6C37318 ||
       *(uintptr_t *)((char *)owner+0x20)!=gf_image+0x6C37358) {
        if(owner)gf_release(owner);return 0;
    }
    uint32_t key=*(uint32_t *)((char *)original+0x78);
    void **command_result=((void **(*)(void **,const void *,uint32_t,void *))(GARAGE_FILTER_ADDRESS(0x30871C0)))(
        &command,(char *)original+0x58,key,(char *)owner+0x20);
    gf_release(owner);
    if(command_result!=&command || !command || command==original ||
       *(uintptr_t *)command!=gf_image+0x6C371E0 || !gf_page_valid(page)) {
        if(command)gf_release(command);return 0;
    }
    /* Factory output ownership moves to the newly constructed row. Its normal
     * destructor releases the command, whose raw captures create no cycle. */
    *(void **)((char *)row+0x80)=command;return 1;
}
/* A native row deliberately does not retain its source. Keep an explicit
 * source pin and a final row reference together until projection/backup owners
 * have been released. Failed refresh preparation remains bounded and is drained
 * with the retained page's other recovery state at finished(). */
static struct GarageNativeClones {
    void *page;uint32_t count;
    struct { void *row,*source; } rows[GARAGE_LIMIT];
} *gf_clones;
static int gf_clone(void *page,void *template_row,void **out)
{
    *out=NULL;
    if(!gf_context() || !gf_page_valid(page) || !template_row ||
       *(uintptr_t *)template_row!=gf_image+0x6E25248 || !gf_clone_guard())return 0;
    void *source=*(void **)((char *)template_row+0x60);
    uint32_t index=*(uint32_t *)((char *)template_row+0x68),model=0;
    if(!source || *(uintptr_t *)source!=gf_image+0x6E4A1D8 ||
       *(uintptr_t *)(gf_image+0x6E4A250)!=gf_image+0x40F15F0 ||
       *(uintptr_t *)(gf_image+0x6E25390)!=gf_image+0x4122EE0 ||
       !gf_model(template_row,&model))return 0;
    void *data=*(void **)((char *)source+0xB8);
    if(!data || *(uintptr_t *)data!=gf_image+0x6C94A30)return 0;
    if(gf_clones && (gf_clones->page!=page || gf_clones->count==GARAGE_LIMIT))return 0;
    if(!gf_clones) {
        gf_clones=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*gf_clones));if(!gf_clones)return 0;
        gf_clones->page=page;
    }
    /* Fresh constructor chain42A2490 ->411A210 ->30AAC20 ->30A6B30
     * ->3C4E260 establishes the AVUI DWORD reference count at source+8. */
    uint32_t references=*(uint32_t *)((char *)source+8);
    if(!references || references==UINT32_MAX)return 0;
    gf_retain(source);
    void *row=NULL;
    void **result=((void **(*)(void *,void **,void *,uint32_t))(GARAGE_FILTER_ADDRESS(0x40F15F0)))(source,&row,source,index);
    if(result!=&row || !row || row==template_row) {
        if(row && row!=template_row && *(uintptr_t *)row==gf_image+0x6E25248)gf_release(row);
        gf_release(source);return 0;
    }
    /* The exact factory supplies an AVUI retained object. Refuse an unexpected
     * type before invoking model getters; its bytes are guarded above. */
    if(*(uintptr_t *)row!=gf_image+0x6E25248) { gf_release(row);gf_release(source);return 0; }
    uint32_t created_model=0;
    if(!gf_page_valid(page) || *(void **)((char *)template_row+0x60)!=source ||
       *(uint32_t *)((char *)template_row+0x68)!=index ||
       *(void **)((char *)row+0x60)!=source || *(uint32_t *)((char *)row+0x68)!=index ||
       !gf_model(row,&created_model) || created_model!=model) { gf_release(row);gf_release(source);return 0; }
    if(!gf_clone_command(page,template_row,row)) { gf_release(row);gf_release(source);return 0; }
    gf_retain(row);
    gf_clones->rows[gf_clones->count].row=row;
    gf_clones->rows[gf_clones->count++].source=source;
    *out=row;return 1;
}
static int gf_append(void *p,void *row)
{
    uint32_t before=0,after=0;if(!gf_count(p,&before) || before==GARAGE_LIMIT)return 0;
    ((void (*)(void *,uint32_t,void *))(GARAGE_FILTER_ADDRESS(0x30B8630)))(p,before,row);
    return gf_count(p,&after) && after==before+1;
}
static void gf_notify(void *receiver,void *property)
{
#ifdef GARAGE_FILTER_NOTIFY
    GARAGE_FILTER_NOTIFY(receiver,property);
#else
    unsigned char args[0x28]={0};
    ((void *(*)(void *))(GARAGE_FILTER_ADDRESS(0x3C4E260)))(args);
    *(uintptr_t *)args=gf_image+0x63F8D38;memcpy(args+0x20,&property,8);gf_retain(property);
    ((void (*)(void *,void *,void *,void *))(GARAGE_FILTER_ADDRESS(0x3B9D7B0)))(receiver,property,receiver,args);
    gf_release(property);((void (*)(void *))(GARAGE_FILTER_ADDRESS(0x3C4F490)))(args);
#endif
}
static int gf_assign(void *page,void *list)
{
    if(!gf_context() || !gf_page_valid(page) || !list || *(uintptr_t *)list!=gf_image+0x7031DB0)return 0;
    void **slot=(void **)((char *)page+0x4D0),*old=*slot;
    if(old!=list) {
        gf_retain(list);*slot=list;gf_release(old);
        /* The similarly shaped 4DB2BC0 setter notifies another descriptor.
         * This exact field/getter/descriptor contract is independently proven. */
        gf_notify(page,(void *)(gf_image+0xAB13800));
    }
    return *slot==list;
}
static int gf_select(void *page,void *row)
{
    if(!gf_context() || !gf_page_valid(page))return 0;
    ((void (*)(void *,void *))(GARAGE_FILTER_ADDRESS(0x4D94D10)))(page,row);
    return *(void **)((char *)page+0x4C0)==row;
}
static int gf_groups(void *page)
{
    if(!gf_context() || !gf_page_valid(page))return 0;
    ((void (*)(void *))(GARAGE_FILTER_ADDRESS(0x4D8EEB0)))(page);
    return gf_page_valid(page);
}
static int gf_page_attachment(void *page);
typedef struct {
    void *row,*label;uint32_t key;unsigned char selected,start;
} GarageNativeRowState;
static struct GarageNativeBackup {
    void *page,*groups;int32_t index;uint32_t count;
    GarageNativeRowState rows[GARAGE_LIMIT];
} *gf_backup;
static int gf_capture(void *page,void **rows,uint32_t count)
{
    if(count>GARAGE_LIMIT || !gf_page_valid(page) || (gf_backup && gf_backup->page!=page))return 0;
    if(!gf_backup) {
        gf_backup=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*gf_backup));if(!gf_backup)return 0;
        gf_backup->page=page;gf_backup->groups=*(void **)((char *)page+0x528);gf_retain(gf_backup->groups);
        memcpy(&gf_backup->index,(char *)page+0x530,4);
    }
    for(unsigned i=0;i<count;i++) {
        if(*(uintptr_t *)rows[i]!=gf_image+0x6E25248)return 0;
        unsigned seen=0;
        for(unsigned j=0;j<gf_backup->count;j++)if(gf_backup->rows[j].row==rows[i]) { seen=1;break; }
        if(seen)continue; /* Never recapture metadata changed by an earlier projection. */
        if(gf_backup->count==GARAGE_LIMIT)return 0;
        GarageNativeRowState *s=&gf_backup->rows[gf_backup->count++];s->row=rows[i];
        gf_retain(s->row);
        s->label=*(void **)((char *)rows[i]+0x78);gf_retain(s->label);
        memcpy(&s->key,(char *)rows[i]+0x88,4);
        s->selected=*((unsigned char *)rows[i]+0x73);s->start=*((unsigned char *)rows[i]+0x74);
    }
    return 1;
}
static void gf_swap(void **slot,void *value)
{ if(*slot!=value) { void *old=*slot;gf_retain(value);*slot=value;gf_release(old); } }
static int gf_restore(void *page,void *list,void *selection)
{
    if(!gf_context() || !gf_backup || gf_backup->page!=page || *(uintptr_t *)page!=gf_image+0x7043360)return 0;
    /* Restore only after a successful registry read proves detachment. An
     * unreadable registry is UNKNOWN, never permission to touch a closed UI.
     * There are no active-control/index setters on this cleanup path. */
    if(gf_page_attachment(page)!=0)return 0;
    gf_swap((void **)((char *)page+0x4D0),list);
    gf_swap((void **)((char *)page+0x528),gf_backup->groups);
    gf_swap((void **)((char *)page+0x4C0),selection);
    memcpy((char *)page+0x530,&gf_backup->index,4);
    for(unsigned i=0;i<gf_backup->count;i++) {
        GarageNativeRowState *s=&gf_backup->rows[i];
        gf_swap((void **)((char *)s->row+0x78),s->label);
        memcpy((char *)s->row+0x88,&s->key,4);
        *((unsigned char *)s->row+0x73)=s->selected;*((unsigned char *)s->row+0x74)=s->start;
    }
    return *(void **)((char *)page+0x4D0)==list && *(void **)((char *)page+0x528)==gf_backup->groups &&
           *(void **)((char *)page+0x4C0)==selection;
}
static void (*gf_finished_extension)(void *page);
static void gf_finished(void *page)
{
    if(gf_backup && gf_backup->page==page) {
        for(unsigned i=0;i<gf_backup->count;i++) {
            gf_release(gf_backup->rows[i].label);gf_release(gf_backup->rows[i].row);
        }
        gf_release(gf_backup->groups);HeapFree(GetProcessHeap(),0,gf_backup);gf_backup=NULL;
    }
    if(gf_clones && gf_clones->page==page) {
        for(unsigned i=0;i<gf_clones->count;i++) {
            gf_release(gf_clones->rows[i].row);
            gf_release(gf_clones->rows[i].source);
        }
        HeapFree(GetProcessHeap(),0,gf_clones);gf_clones=NULL;
    }
    if(gf_finished_extension)gf_finished_extension(page);
}
static GarageFilterAPI gf_api={gf_context,gf_page_valid,gf_retain,gf_release,gf_collection,gf_selection,
    gf_create,gf_count,gf_get,gf_model,gf_append,gf_assign,gf_select,gf_groups,gf_capture,gf_restore,gf_finished,gf_clone,NULL,NULL,NULL};
/* A complete, stable scan can also successfully find no garage page. */
static int gf_lookup_page(void **page)
{
#ifdef GARAGE_FILTER_LOOKUP_PAGE
    return GARAGE_FILTER_LOOKUP_PAGE(page);
#else
    *page=NULL;if(!gf_context())return 0;
    AccountBarSearch *search=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*search));if(!search)return 0;
    search->base=gf_image;search->read=gf_word;search->garage=1;
    if(account_bar_locate(search))*page=(void *)search->bar;
    int complete=!search->failed;
    HeapFree(GetProcessHeap(),0,search);return complete;
#endif
}
static int gf_page_attachment(void *page)
{
    /* Captured generic activation sets +3E1; explicit deactivation clears it
     * before subscription cleanup. Absence alone cannot authorize restoration
     * when an unfamiliar callback wrapper hides a still-active page. */
    if(!page || *(uintptr_t *)page!=gf_image+0x7043360)return -1;
    if(*((unsigned char *)page+0x3E1))return 1;
#ifdef GARAGE_FILTER_PAGE_ATTACHMENT
    return GARAGE_FILTER_PAGE_ATTACHMENT(page);
#else
    void *found=NULL;if(!gf_lookup_page(&found))return -1;
    return found==page ? 1:0;
#endif
}
