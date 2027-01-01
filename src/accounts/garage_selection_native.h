#pragma once
/* Observe the existing Get In Car action. Only an owned callback instance is
 * changed; all stock methods, including action dispatch, remain delegated.
 * Include after the native filter's shared/input/filter/retired declarations. */
static uintptr_t gs_shadow[7];
static void *gs_popup,*gs_page;
static volatile LONG gs_hooks;
static uint64_t gs_serial;
static AccountViewTicket gs_ticket;
static int gs_ready;
static void *gs_bound_row;
#include "accounts/garage_popup_options.h"
static void gs_action(void *function);
static void *gs_copy(void *source,void *destination)
{
    void *result=((void *(*)(void *,void *))(gf_image+0x4DCE1B0))(source,destination);
    if(result) { *(uintptr_t *)result=(uintptr_t)(gs_shadow+1);InterlockedIncrement(&gs_hooks); }
    return result;
}
static void gs_destroy(void *function,unsigned char free_memory)
{
    InterlockedDecrement(&gs_hooks);
    ((void (*)(void *,unsigned char))(gf_image+0x448A30))(function,free_memory);
}
static int gs_guard(void)
{
    static const uintptr_t methods[]={0x4DCE1B0,0x4DCE1B0,0x4DCFF10,0x4DD22E0,0x448A30,0x42CA60};
    static const struct { uintptr_t rva;unsigned bytes;unsigned char digest[32]; } contracts[]={
        {0x4DCFF10,117,{0xee,0xe3,0x68,0xe0,0xd8,0x34,0x2b,0x8a,0xcd,0x80,0xb9,0x45,0xca,0x02,0x1a,0x94,0xc7,0xc4,0x08,0xa1,0x06,0x64,0x0e,0xa8,0xbc,0x29,0x9f,0x70,0xa0,0x73,0xc6,0xd5}},
        {0x4DCE1B0,32,{0x4c,0x6f,0xe8,0x94,0xe5,0x68,0xd2,0xd2,0x66,0xeb,0xe2,0x6a,0xf1,0x20,0x7b,0xfc,0x32,0xbf,0xd0,0x12,0x9e,0xdd,0xf0,0x70,0xd8,0x09,0xa9,0x93,0x91,0xcd,0x74,0x56}},
        {0x50DBE50,64,{0x9f,0x70,0x56,0x18,0xe3,0x3c,0xbd,0x81,0x9d,0x55,0xa4,0x0f,0x93,0x65,0x1c,0x8d,0x0a,0xdf,0x21,0x22,0x77,0xf7,0x3a,0x98,0x7b,0xd0,0xfe,0xb0,0xb8,0x3a,0xf6,0x10}},
        {0x50C41A0,308,{0x20,0xba,0x24,0xbd,0x69,0x44,0xa9,0x33,0xc2,0x0f,0xcc,0x0f,0x58,0x39,0xc4,0xc7,0x01,0x47,0x3e,0xbd,0x06,0xa9,0x89,0x13,0x5a,0xc2,0xe1,0x18,0x79,0x63,0xfc,0x25}},
        {0x506F540,232,{0x0f,0xa0,0x3b,0x6c,0xd6,0xa0,0x36,0xe3,0x0d,0x6b,0x21,0x8c,0x8d,0xac,0x77,0x0c,0x72,0x13,0x2b,0xd0,0xfc,0xfe,0x11,0x0b,0x22,0xcc,0xe2,0x01,0xcc,0x41,0x2e,0xb9}},
        {0x506F630,675,{0xdd,0x5a,0x12,0x6e,0x5b,0xf8,0x8a,0x83,0x40,0x84,0x2d,0x8a,0x2b,0x4c,0xd4,0xf6,0xc5,0xc9,0x35,0xc8,0xdb,0x62,0x72,0xbc,0x33,0x9a,0x81,0x84,0xdc,0x0e,0xa6,0xc1}},
        {0x414FA70,32,{0xfc,0x9e,0x2f,0x22,0x95,0x36,0x5f,0xbb,0x25,0x7e,0x5b,0x4e,0x4a,0xcf,0xe6,0xfe,0xc6,0x04,0xb3,0xfb,0xca,0x7e,0x52,0x64,0xc8,0x6e,0xc8,0x41,0xb5,0x34,0xc7,0x58}},
    };
    unsigned char bytes[675],digest[32];
    for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++) {
        SIZE_T got=0;
        if(!ReadProcessMemory(GetCurrentProcess(),(void *)(gf_image+contracts[i].rva),bytes,contracts[i].bytes,&got) || got!=contracts[i].bytes)return 0;
        auth_sha256(bytes,contracts[i].bytes,digest);if(memcmp(digest,contracts[i].digest,32))return 0;
    }
    for(unsigned i=0;i<6;i++) {
        uint64_t value=0;
        if(!gf_word(NULL,gf_image+0x704EC98+i*8,&value) || value!=gf_image+methods[i])return 0;
    }
    if(!gs_ready) {
        uint64_t locator=0;
        if(!gf_word(NULL,gf_image+0x704EC90,&locator) || locator<gf_image || locator>=gf_image+0xB3C0000)return 0;
        gs_shadow[0]=locator;
        for(unsigned i=0;i<6;i++)gs_shadow[i+1]=gf_image+methods[i];
        gs_shadow[1]=gs_shadow[2]=(uintptr_t)gs_copy;
        gs_shadow[3]=(uintptr_t)gs_action;gs_shadow[5]=(uintptr_t)gs_destroy;
        gs_ready=1;
    }
    return 1;
}
static int gs_lookup(void **popup)
{
    *popup=NULL;
    AccountBarSearch *search=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*search));if(!search)return 0;
    search->base=gf_image;search->read=gf_word;search->garage=1;search->page_type=0x70EAF38;
    if(account_bar_locate(search))*popup=(void *)search->bar;
    int complete=!search->failed;HeapFree(GetProcessHeap(),0,search);return complete;
}
typedef struct { void *functions[256];unsigned count;int restore; } GarageSelectionScan;
static int gs_function(GarageSelectionScan *scan,uintptr_t function,unsigned depth)
{
    if(!function)return 1;
    uint64_t table=0,next=0,owner=0,page=0,popup=0,row=0;
    if(depth>4 || !account_bar_address(function) || !gf_word(NULL,function,&table))return 0;
    if(table==gf_image+0x704EC98 || table==(uintptr_t)(gs_shadow+1)) {
        if(!gf_word(NULL,function+8,&page) || !gf_word(NULL,function+0x10,&popup) ||
           !gf_word(NULL,function+0x18,&row) || page!=(uintptr_t)gs_page || popup!=(uintptr_t)gs_popup ||
           !account_bar_address(row) || !gf_word(NULL,row,&owner) || owner!=gf_image+0x6E25248)return 0;
        for(unsigned i=0;i<scan->count;i++)if(scan->functions[i]==(void *)function)return 1;
        if(scan->count==256)return 0;
        scan->functions[scan->count++]=(void *)function;return 1;
    }
    if(table==gf_image+0x70DC058 || table==gf_image+0x70DC090) {
        if(!gf_word(NULL,function+0x50,&owner) || owner!=(uintptr_t)gs_popup ||
           !gf_word(NULL,function+0x40,&next))return 0;
    } else if(table==gf_image+0x70DBFB0) {
        if(!gf_word(NULL,function+8,&owner) || owner!=(uintptr_t)gs_popup ||
           !gf_word(NULL,function+0x48,&next))return 0;
    } else return 1; /* Other stock callbacks are outside this observer. */
    return next!=function && gs_function(scan,(uintptr_t)next,depth+1);
}
static int gs_bindings(int restore)
{
    gs_bound_row=NULL;
    if(!gs_popup || *(uintptr_t *)gs_popup!=gf_image+0x70EAF38)return -1;
    GarageSelectionScan scan={.restore=restore};
    for(unsigned list=0;list<2;list++) {
        uintptr_t offset=list ? 0x2D8:0x2C8;uint64_t head=0,count=0,node=0,tail=0;
        if(!gf_word(NULL,(uintptr_t)gs_popup+offset,&head) || !gf_word(NULL,(uintptr_t)gs_popup+offset+8,&count) || count>128)return -1;
        if(!head && !count)continue;
        if(!account_bar_address(head) || !gf_word(NULL,head,&node) || !gf_word(NULL,head+8,&tail))return -1;
        uintptr_t previous=head;
        for(unsigned n=0;n<count;n++) {
            uint64_t next=0,prev=0,function=0;
            if(node==head || !account_bar_address(node) || !gf_word(NULL,node,&next) ||
               !gf_word(NULL,node+8,&prev) || prev!=previous || !gf_word(NULL,node+0x50,&function) ||
               !gs_function(&scan,(uintptr_t)function,0))return -1;
            previous=(uintptr_t)node;node=next;
        }
        if(node!=head || tail!=previous)return -1;
    }
    uint64_t selection=0;
    if(!gf_word(NULL,(uintptr_t)gs_popup+0x468,&selection) || !gs_function(&scan,(uintptr_t)selection,0))return -1;
    void *bound_row=NULL;int ambiguous=0;
    for(unsigned i=0;i<scan.count;i++) {
        void *row=*(void **)((char *)scan.functions[i]+0x18);
        if(!bound_row)bound_row=row;else if(bound_row!=row)ambiguous=1;
        uintptr_t *table=scan.functions[i];
        if(restore && *table==(uintptr_t)(gs_shadow+1)) { *table=gf_image+0x704EC98;InterlockedDecrement(&gs_hooks); }
        else if(!restore && *table==gf_image+0x704EC98) { *table=(uintptr_t)(gs_shadow+1);InterlockedIncrement(&gs_hooks); }
    }
    if(!restore && !ambiguous)gs_bound_row=bound_row;
    return (int)scan.count;
}
static int gs_retire(void)
{
    if(gs_popup && gs_bindings(1)<0)return 0;
    if(gs_hooks)return 0;
    if(gs_popup)gf_release(gs_popup);if(gs_page)gf_release(gs_page);
    gs_popup=gs_page=gs_bound_row=NULL;memset(&gs_ticket,0,sizeof(gs_ticket));return 1;
}
static int gs_tick(int enabled)
{
    if(!gf_context())return 0;
    void *popup=NULL;
    if(enabled && !gs_lookup(&popup))return 0;
    if(!enabled || !popup || popup!=gs_popup || filter->page!=gs_page) {
        if(!gs_retire())return 0;
    }
    if(!enabled || !popup || !filter->page || !*((unsigned char *)popup+0x3E1))return 1;
    if(!gs_popup) {
        gs_popup=popup;gs_page=filter->page;gf_retain(gs_popup);gf_retain(gs_page);
        gs_ticket=account_view_ticket(&input->account);
    }
    int bindings=gs_bindings(0);
    uint64_t now=GetTickCount64();
    if(bindings>0 && gs_bound_row && input && !retired && input->enabled && input->heartbeat &&
       now>=input->heartbeat && now-input->heartbeat<=GARAGE_FILTER_TTL &&
       input->account.generation==gs_ticket.generation && auth_equal(input->account.session,gs_ticket.session,16) &&
       garage_presentation_current(&input->view,&input->account,now)) {
        for(unsigned i=0;i<filter->count;i++)if(filter->rows[i]==gs_bound_row) {
            uint32_t model=0;int owned=0;
            for(unsigned j=0;j<input->view.count;j++)if(input->view.cars[j].model==filter->instances[i].model &&
               auth_equal(input->view.cars[j].id,filter->instances[i].id,16)) { owned=1;break; }
            if(owned && gf_model(gs_bound_row,&model) && model==filter->instances[i].model)
                gpo_last_result=gpo_get_in_car(gs_popup);
            break;
        }
    }
    return bindings>=0;
}
static void gs_action(void *function)
{
    if(gpo_programmatic && gf_context())return;
    /* Original invoke expects no extra arguments and resolves the selected
     * enum item itself. Match that exact read-only getter/type check first. */
    if(gf_context() && shared && input && filter && !retired && gs_popup &&
       *(void **)((char *)function+8)==gs_page && *(void **)((char *)function+0x10)==gs_popup &&
       *(uintptr_t *)gs_popup==gf_image+0x70EAF38 && *((unsigned char *)gs_popup+0x3E1)) {
        void *choice=((void *(*)(void *))(gf_image+0x50DBE50))(gs_popup);
        void *kind=((void *(*)(unsigned))(gf_image+0x414FA70))(0);
        if(choice && ((unsigned char (*)(void *,void *))(gf_image+0x3C67410))(choice,kind) &&
           *(uint32_t *)((char *)choice+0x48)==0 && WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) {
            uint64_t now=GetTickCount64();void *row=*(void **)((char *)function+0x18);
            if(shared->magic==GARAGE_FILTER_MAGIC && shared->bytes==sizeof(*shared) && shared->enabled &&
               shared->heartbeat && now>=shared->heartbeat && now-shared->heartbeat<=GARAGE_FILTER_TTL &&
               shared->account.generation==gs_ticket.generation && auth_equal(shared->account.session,gs_ticket.session,16) &&
               filter->page==gs_page && garage_presentation_current(&shared->view,&shared->account,now)) {
                for(unsigned i=0;i<filter->count;i++)if(filter->rows[i]==row) {
                    uint32_t model=0;int owned=0;
                    for(unsigned j=0;j<shared->view.count;j++)if(shared->view.cars[j].model==filter->instances[i].model &&
                       auth_equal(shared->view.cars[j].id,filter->instances[i].id,16)) { owned=1;break; }
                    if(owned && gf_model(row,&model) && model==filter->instances[i].model && gs_serial!=UINT64_MAX) {
                        GarageSelectionCommit event={.serial=++gs_serial,.generation=shared->account.generation,
                            .revision=shared->view.revision,.model=model};
                        memcpy(event.session,shared->account.session,16);memcpy(event.instance,filter->instances[i].id,16);
                        shared->committed=event;
                    }
                    break;
                }
            }
            ReleaseMutex(mutex);
        }
    }
    ((void (*)(void *))(gf_image+0x4DCFF10))(function);
}
