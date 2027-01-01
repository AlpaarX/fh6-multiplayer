#pragma once
/* Native catalogue presentation rows. No SQL table, saved asset, or catalogue
 * getter is changed. Include after garage_filter_native_api.h. */
#include <stdlib.h>
typedef int (*GcfSelect)(void *page,void *row);
enum { GCF_ROW_LIMIT=GARAGE_LIMIT*2 };
typedef struct { uint32_t model,index; } GcfIndex;
typedef struct {
    void *page,*source,*label_command,*data;
    GcfIndex *index;
    uint32_t count,rows_count,failed;
    uint64_t started;
    struct { void *row,*source; } rows[GCF_ROW_LIMIT];
} GcfState;
static GcfState *gcf_state;
/* Loaded query data owns no page/provider. Keep only its ordinary source ref
 * and value index between pages; every command/row is rebuilt for the new page.
 * The owner clears this cache on authentication/session changes and retirement. */
static struct {void *source,*data;GcfIndex *index;uint32_t count;} gcf_cache;
static int gcf_cache_idle(void) {return !gcf_cache.source && !gcf_cache.index;}
static void gcf_cache_clear(void)
{
    if(!gf_context())return;
    if(gcf_cache.source)gf_release(gcf_cache.source);
    if(gcf_cache.index)HeapFree(GetProcessHeap(),0,gcf_cache.index);
    memset(&gcf_cache,0,sizeof(gcf_cache));
}
static GcfSelect gcf_select;
static int gcf_ready;
static uint32_t gcf_last_error;
static volatile LONG gcf_live_callbacks;
static uintptr_t gcf_function_table[5];
static int gcf_guard(void);
static int gcf_registered_row(void *row)
{
    if(!gcf_state || !row)return 0;
    void *source=*(void **)((char *)row+0x60);
    for(unsigned i=0;i<gcf_state->rows_count;i++)
        if(gcf_state->rows[i].row==row && gcf_state->rows[i].source==source)return 1;
    return 0;
}
static void gcf_configure(GcfSelect select)
{
    if(!gcf_live_callbacks || select==gcf_select)gcf_select=select;
}
static int gcf_read(uintptr_t at,void *out,size_t bytes)
{
    SIZE_T got=0;
    return at>=0x10000 && at<UINT64_C(0x800000000000) && bytes<=65536 &&
        bytes<=UINT64_C(0x800000000000)-at &&
        ReadProcessMemory(GetCurrentProcess(),(void *)at,out,bytes,&got) && got==bytes;
}
static int gcf_word(uintptr_t at,uint64_t *out)
{ return account_bar_address(at) && gcf_read(at,out,8); }
static int gcf_fail(unsigned error)
{
    gcf_last_error=error;gcf_ready=0;
    if(gcf_state)gcf_state->failed=1;
    return 0;
}
/* Commands have the same small callable ABI as the native row SelectCommand.
 * The retained registry/page and a caller popup context own the raw captures. */
typedef struct { uintptr_t *table;void *page,*row; } GcfFunction;
static void *gcf_copy(void *source,void *destination)
{
    *(GcfFunction *)destination=*(GcfFunction *)source;
    InterlockedIncrement(&gcf_live_callbacks);return destination;
}
static void gcf_destroy(void *function,unsigned char free_memory)
{
    InterlockedDecrement(&gcf_live_callbacks);
    if(free_memory)((void (*)(void *,size_t))(GARAGE_FILTER_ADDRESS(0x42E0D0)))(function,sizeof(GcfFunction));
}
static const void *gcf_type(void *function)
{ (void)function;return &gcf_type; }
static void gcf_invoke(void *function)
{
    GcfFunction *capture=function;
    if(!gf_context() || !gcf_select || !gcf_state || !gcf_ready ||
       capture->page!=gcf_state->page || !gf_page_valid(capture->page) ||
       !capture->row || *(uintptr_t *)capture->row!=gf_image+0x6E25248 ||
       !gcf_registered_row(capture->row))return;
    gcf_select(capture->page,capture->row);
}
static int gcf_command(void *row)
{
    GcfState *state=gcf_state;void *original=state->label_command;
    if(!original || *(uintptr_t *)original!=gf_image+0x6C371E0 ||
       *(uintptr_t *)((char *)original+0x48)!=gf_image+0x6C37290 ||
       *(void **)((char *)row+0x80))return 0;
    struct { GcfFunction function;unsigned char padding[0x20];void *interface; } callback={0};
    _Static_assert(sizeof(callback)==0x40,"native catalogue command callable ABI");
    _Static_assert(offsetof(__typeof__(callback),interface)==0x38,"native command interface offset");
    callback.function=(GcfFunction){gcf_function_table,state->page,row};callback.interface=&callback.function;
    InterlockedIncrement(&gcf_live_callbacks);
    void *owner=NULL,*command=NULL;
    void **result=((void **(*)(void **,void *))(GARAGE_FILTER_ADDRESS(0x3088A40)))(&owner,&callback);
    if(callback.interface) { gcf_destroy(callback.interface,0);callback.interface=NULL; }
    if(result!=&owner || !owner || *(uintptr_t *)owner!=gf_image+0x6C37318 ||
       *(uintptr_t *)((char *)owner+0x20)!=gf_image+0x6C37358) {
        if(owner)gf_release(owner);return 0;
    }
    result=((void **(*)(void **,const void *,uint32_t,void *))(GARAGE_FILTER_ADDRESS(0x30871C0)))(
        &command,(char *)original+0x58,*(uint32_t *)((char *)original+0x78),(char *)owner+0x20);
    gf_release(owner);
    if(result!=&command || !command || command==original || *(uintptr_t *)command!=gf_image+0x6C371E0) {
        if(command)gf_release(command);return 0;
    }
    *(void **)((char *)row+0x80)=command;return 1;
}
static int gcf_index_compare(const void *left,const void *right)
{
    const GcfIndex *a=left,*b=right;
    if(a->model!=b->model)return a->model>b->model ? 1:-1;
    return a->index==b->index ? 0:a->index>b->index ? 1:-1;
}
static int gcf_make_index(void *data)
{
    uint64_t kind=0,begin=0,end=0,rows=0,rows_end=0;
    if(!gcf_word((uintptr_t)data,&kind) || kind!=gf_image+0x6C94A30 ||
       !gcf_word((uintptr_t)data+8,&begin) || !gcf_word((uintptr_t)data+16,&end) ||
       begin>end || (end-begin)%40 || !(end-begin) || (end-begin)/40>512 ||
       !gcf_word((uintptr_t)data+0x20,&rows) || !gcf_word((uintptr_t)data+0x28,&rows_end) ||
       rows>rows_end || (rows_end-rows)%8 || !(rows_end-rows) || (rows_end-rows)/8>16384)return 0;
    uint32_t column=UINT32_MAX;
    for(uint32_t i=0;i<(end-begin)/40;i++) {
        unsigned char name[32];uint64_t length=0,capacity=0,characters=begin+i*40;
        if(!gcf_read(characters,name,sizeof(name)))return 0;
        memcpy(&length,name+16,8);memcpy(&capacity,name+24,8);
        if(length>capacity || capacity>65536)return 0;
        if(length!=7)continue;
        if(capacity>15) { memcpy(&characters,name,8);if(!gcf_read(characters,name,7))return 0; }
        static const char expected[]="modelid";int matches=1;
        for(unsigned j=0;j<7;j++)if((name[j]|0x20)!=(unsigned char)expected[j])matches=0;
        if(matches) { if(column!=UINT32_MAX)return 0;column=i; }
    }
    if(column==UINT32_MAX)return 0;
    uint32_t count=(uint32_t)((rows_end-rows)/8);
    GcfIndex *index=HeapAlloc(GetProcessHeap(),0,(size_t)count*sizeof(*index));if(!index)return 0;
    for(uint32_t i=0;i<count;i++) {
        uint64_t record=0,model=0;unsigned char cell[16];
        if(!gcf_word(rows+i*8,&record) || record>UINTPTR_MAX-column*16 ||
           !gcf_read(record+column*16,cell,sizeof(cell))) { HeapFree(GetProcessHeap(),0,index);return 0; }
        memcpy(&model,cell+8,8);
        if(cell[0]!=2 || !model || model>UINT32_MAX) { HeapFree(GetProcessHeap(),0,index);return 0; }
        index[i]=(GcfIndex){(uint32_t)model,i};
    }
    qsort(index,count,sizeof(*index),gcf_index_compare);
    gcf_state->index=index;gcf_state->count=count;gcf_state->data=data;return 1;
}
/* Return1 only when a new typed catalogue becomes ready; 0 pending/no change.
 * Call before initial projection so the command label is pinned from stock. */
static int gcf_tick(void *page)
{
    if(!gf_context() || !gcf_select || !gf_page_valid(page))return 0;
    if(gcf_state && gcf_state->page!=page)return 0;
    if(!gcf_state) {
        if(!gcf_guard())return gcf_fail(1);
        GcfState *state=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*state));if(!state)return gcf_fail(2);
        state->page=page;gf_retain(page);state->started=GetTickCount64();gcf_state=state;gcf_ready=0;gcf_last_error=0;
        void *list=*(void **)((char *)page+0x4D0),*first=NULL;uint32_t count=0;
        if(!gf_count(list,&count) || !count || !gf_get(list,0,&first))return gcf_fail(3);
        void *command=*(void **)((char *)first+0x80);
        if(*(uintptr_t *)first!=gf_image+0x6E25248 ||
           !*(void **)((char *)first+0x60) || *(uintptr_t *)*(void **)((char *)first+0x60)!=gf_image+0x6E4A1D8 ||
           !command || *(uintptr_t *)command!=gf_image+0x6C371E0 ||
           *(uintptr_t *)((char *)command+0x48)!=gf_image+0x6C37290) { gf_release(first);return gcf_fail(4); }
        uint64_t length=*(uint64_t *)((char *)command+0x68),capacity=*(uint64_t *)((char *)command+0x70);
        if(length>128 || capacity<length || capacity>4096) { gf_release(first);return gcf_fail(4); }
        gf_retain(command);state->label_command=command;gf_release(first);
        void *provider=((void *(*)(void *))(GARAGE_FILTER_ADDRESS(0x4D6C910)))(page);
        uint64_t kind=0,provider_data=0,hub=0,db=0;
        if(provider!=(char *)page+0x4E0 || !gcf_word((uintptr_t)provider,&kind) || kind!=gf_image+0x64D0F88 ||
           !gcf_word((uintptr_t)provider+0x10,&provider_data) || !provider_data ||
           !gcf_word(gf_image+0xA8AC0C8,&hub) || !gcf_word(hub,&kind) || kind!=gf_image+0x6572530 ||
           !gcf_word(hub+0x160,&db) || !gcf_word(db,&kind) || kind!=gf_image+0x6C944B0)return gcf_fail(5);
        unsigned char readable=0;if(!gcf_read(provider_data+0x64F,&readable,1))return gcf_fail(5);
        if(gcf_cache.source) {
            uint64_t source_kind=0,installed=0,data_kind=0;uint32_t references=0;
            if(gcf_cache.index && gcf_cache.count && gcf_cache.count<=16384 &&
               gcf_word((uintptr_t)gcf_cache.source,&source_kind) && source_kind==gf_image+0x6E4A060 &&
               gcf_read((uintptr_t)gcf_cache.source+8,&references,sizeof(references)) && references &&
               gcf_word((uintptr_t)gcf_cache.source+0xB8,&installed) && installed==(uintptr_t)gcf_cache.data &&
               gcf_word(installed,&data_kind) && data_kind==gf_image+0x6C94A30) {
                state->source=gcf_cache.source;state->data=gcf_cache.data;
                state->index=gcf_cache.index;state->count=gcf_cache.count;
                memset(&gcf_cache,0,sizeof(gcf_cache));gcf_ready=1;return 1;
            }
            gcf_cache_clear();
        }
        void *type=((void *(*)(void))(GARAGE_FILTER_ADDRESS(0x42AA900)))();
        if(!type)return gcf_fail(6);
        void *memory=((void *(*)(size_t,void *))(GARAGE_FILTER_ADDRESS(0x3C4FA00)))(0x170,type);
        if(!memory)return gcf_fail(6);
        state->source=((void *(*)(void *))(GARAGE_FILTER_ADDRESS(0x42A33B0)))(memory);
        if(state->source!=memory || *(uintptr_t *)state->source!=gf_image+0x6E4A060 ||
           !*(uint32_t *)((char *)state->source+8) || *(uint16_t *)((char *)state->source+0x148))return gcf_fail(6);
        ((void (*)(void *,void *,const char *))(GARAGE_FILTER_ADDRESS(0x42B1730)))(state->source,provider,"1=1");
    }
    GcfState *state=gcf_state;if(state->failed || gcf_ready)return 0;
    uint64_t data=0,future=0,kind=0;
    if(!gcf_word((uintptr_t)state->source+0xB8,&data))return gcf_fail(7);
    /* B8 is installed data. Pending future C8 can legitimately be cleared. */
    if(!data && gcf_word((uintptr_t)state->source+0xC8,&future) && future) {
        if(!gcf_word(future,&kind) || kind!=gf_image+0x6C95EA8)return gcf_fail(7);
        ((unsigned char (*)(void *))(GARAGE_FILTER_ADDRESS(0x4123500)))(state->source);
        if(!gcf_word((uintptr_t)state->source+0xB8,&data))return gcf_fail(7);
    }
    if(!data) { if(GetTickCount64()-state->started>30000)return gcf_fail(8);return 0; }
    if(!gcf_make_index((void *)(uintptr_t)data))return gcf_fail(9);
    gcf_ready=1;return 1;
}
/* Caller receives one owned row reference. Every created row is independent,
 * allowing distinct server instances to share one catalogue model index. */
static int gcf_row(void *page,uint32_t model,void **out)
{
    *out=NULL;GcfState *state=gcf_state;
    if(!gf_context() || !state || state->page!=page || !gcf_ready || state->failed ||
       !gf_page_valid(page) || state->rows_count==GCF_ROW_LIMIT || !model)return 0;
    uint32_t low=0,high=state->count;
    while(low<high) { uint32_t middle=low+(high-low)/2;if(state->index[middle].model<model)low=middle+1;else high=middle; }
    if(low==state->count || state->index[low].model!=model)return 0;
    void *row=NULL;uint32_t index=state->index[low].index;
    gf_retain(state->source);
    void **result=((void **(*)(void *,void **,void *,uint32_t))(GARAGE_FILTER_ADDRESS(0x40F15F0)))(
        state->source,&row,state->source,index);
    uint32_t actual=0;
    if(result!=&row || !row || *(uintptr_t *)row!=gf_image+0x6E25248 ||
       *(void **)((char *)row+0x60)!=state->source || *(uint32_t *)((char *)row+0x68)!=index ||
       !gf_model(row,&actual) || actual!=model || !gcf_command(row)) {
        if(row)gf_release(row);gf_release(state->source);gcf_last_error=10;return 0;
    }
    state->rows[state->rows_count].row=row;state->rows[state->rows_count++].source=state->source;
    gf_retain(row);*out=row;return 1;
}
/* Call only after projected rows/display and filter backup owners are released.
 * Popup contexts separately retain their row/source/page until final destroy. */
static void gcf_finished(void *page)
{
    GcfState *state=gcf_state;
    if(!state || (page && state->page!=page) || !gf_context())return;
    for(unsigned i=0;i<state->rows_count;i++) { gf_release(state->rows[i].row);gf_release(state->rows[i].source); }
    if(gcf_ready && !state->failed && state->source && state->data && state->index && state->count) {
        gcf_cache_clear();
        gcf_cache.source=state->source;gcf_cache.data=state->data;
        gcf_cache.index=state->index;gcf_cache.count=state->count;
        state->source=state->data=NULL;state->index=NULL;state->count=0;
    }
    if(state->source)gf_release(state->source);
    if(state->label_command)gf_release(state->label_command);
    if(state->index)HeapFree(GetProcessHeap(),0,state->index);
    gf_release(state->page);HeapFree(GetProcessHeap(),0,state);gcf_state=NULL;gcf_ready=0;
}
static int gcf_guard(void)
{
#ifdef GARAGE_CATALOG_NATIVE_GUARD
    if(!GARAGE_CATALOG_NATIVE_GUARD())return 0;
    gcf_function_table[0]=gcf_function_table[1]=(uintptr_t)gcf_copy;
    gcf_function_table[2]=(uintptr_t)gcf_invoke;
    gcf_function_table[3]=(uintptr_t)gcf_type;
    gcf_function_table[4]=(uintptr_t)gcf_destroy;
    return 1;
#else
    static int checked;
    if(checked)return checked>0;
    checked=-1;
    static const struct { uintptr_t rva;unsigned bytes;unsigned char digest[32]; } contracts[]={
        {0x42AA900,5,{0x67,0xe8,0x0d,0x4f,0x49,0xa4,0x73,0xd3,0x04,0x92,0xd3,0x60,0x3f,0x71,0x9f,0x45,0xa3,0x66,0xbe,0x6e,0x0d,0x25,0x5e,0xf9,0xbc,0x03,0x69,0x7c,0x73,0xe9,0xb2,0xf7}},
        {0x42A0390,507,{0x63,0x4d,0x44,0x9b,0xf4,0x62,0x28,0x5a,0xe3,0x0d,0xe8,0x34,0x5e,0x2d,0xd3,0x6f,0x20,0xd4,0x38,0x08,0xf9,0x39,0x2d,0x6a,0x30,0xe2,0x53,0x71,0xc3,0xd7,0xc7,0xdc}},
        {0x3C4FA00,81,{0x08,0x95,0xeb,0xb1,0x64,0x19,0x85,0x7c,0xf4,0xc3,0x23,0x6e,0xbd,0x9d,0x9d,0xab,0xff,0x6d,0xf5,0x11,0x63,0x66,0x40,0x40,0x1a,0x37,0x87,0xbc,0x9b,0x8a,0x03,0x33}},
        {0x42A33B0,173,{0x75,0xfe,0xc6,0x35,0xa8,0xb1,0x65,0x91,0x7d,0x57,0xca,0x7b,0xc7,0xd3,0xfe,0x79,0xa9,0xab,0x9a,0xc1,0x5f,0x49,0x6f,0x8e,0xa0,0xba,0xd6,0x46,0x4c,0xf5,0xb6,0x2f}},
        {0x411A210,592,{0x9a,0x4b,0x54,0x5e,0xbc,0x47,0x7f,0x15,0x21,0x2a,0xbc,0x84,0x75,0x02,0xf1,0x4a,0xd7,0x77,0xbc,0x1d,0x82,0x17,0xf6,0xf5,0x69,0xf6,0xac,0xff,0xb7,0xaf,0xc7,0xd6}},
        {0x42B1730,2577,{0xa4,0x47,0xd7,0xf0,0x02,0x22,0x2b,0xd8,0x75,0xbf,0xee,0xa1,0x60,0x36,0xaa,0x1a,0xbb,0x1a,0x96,0xee,0x81,0xa0,0x90,0xdb,0x99,0x83,0xb5,0x50,0x13,0xd3,0xf0,0x5c}},
        {0x42A6670,4677,{0x8f,0xb1,0xcf,0xa8,0x61,0x87,0x05,0x43,0xd6,0xca,0x58,0xb5,0x14,0x78,0x7a,0xb4,0xe5,0x05,0xf6,0x86,0xe1,0xbf,0x05,0x14,0xee,0xfe,0x57,0xfe,0x13,0xee,0xe4,0xb9}},
        {0x30B1120,142,{0xc6,0x30,0xa4,0x0a,0x8b,0xcf,0x4c,0xcc,0x48,0x05,0x58,0x3c,0x44,0xe5,0x9c,0x96,0x49,0x9d,0x81,0xf3,0x1d,0xe7,0x64,0x42,0x6f,0x11,0x91,0xdd,0xa6,0xa0,0x21,0x1a}},
        {0x4123500,56,{0xc4,0x0e,0x4b,0x11,0x48,0x75,0xbe,0xfc,0x2c,0xfe,0x10,0x2e,0x5c,0x7e,0x5a,0xbd,0x78,0x3d,0xa8,0x11,0x90,0xc4,0x40,0x4b,0x64,0x08,0x68,0x57,0x0e,0xc2,0x86,0xb7}},
        {0x40F15F0,149,{0x7c,0xf7,0xed,0xe7,0xb5,0x6a,0xde,0xc4,0x97,0xeb,0x68,0x0b,0x54,0x6b,0x1b,0x3c,0x05,0x37,0x61,0x49,0x78,0x1d,0x30,0x26,0xa8,0x18,0x2a,0x53,0xd8,0x3f,0xe8,0x83}},
        {0x42A4B90,93,{0x41,0xcb,0xce,0xc6,0xca,0x36,0x4e,0x25,0xd5,0xa9,0x72,0x00,0xb2,0xef,0xe2,0xc0,0xd0,0x5d,0x34,0xc6,0x42,0xef,0x21,0xfa,0xe6,0x12,0xf0,0xc5,0x8c,0xa7,0x40,0x84}},
        {0x411B540,178,{0xe9,0x6e,0x32,0x2b,0xde,0x7f,0x38,0x12,0x92,0x96,0xd2,0xf5,0x41,0xda,0xa4,0xc8,0x1e,0x9b,0x46,0x2e,0x10,0x66,0x94,0x1f,0xc9,0x6f,0xc8,0x9a,0x60,0xef,0x46,0xf0}},
        {0x441840,44,{0xea,0x86,0xd4,0x3a,0x8a,0x3c,0x71,0x0a,0x2c,0x89,0x39,0xcc,0x7f,0x7b,0x8f,0x7c,0xe5,0xe5,0x9e,0x85,0xbb,0x49,0xe0,0xea,0xca,0xca,0xd9,0x71,0x88,0xc1,0xa0,0x5d}},
        {0x30B3B70,216,{0xcd,0x70,0x01,0xd5,0x31,0xd4,0x0f,0x32,0xca,0xde,0x1a,0x4e,0x97,0x6c,0xfc,0x46,0xf1,0x80,0x52,0x9f,0xd9,0x05,0x7d,0xc9,0xfd,0x69,0xc0,0x3e,0xdc,0x84,0x55,0x05}},
        {0xBB41F0,8,{0x5d,0x54,0xef,0x3b,0x3e,0xa5,0x6b,0xc1,0xaf,0xae,0x29,0x07,0x57,0x04,0x3d,0x33,0xfa,0x72,0xe1,0x11,0xd5,0x76,0xed,0x13,0x95,0xd8,0xe6,0x4e,0x0a,0x51,0x93,0xad}},
        {0x3D3CFE0,32,{0x7c,0x0a,0xb7,0x9e,0x98,0xf3,0xb4,0x5c,0x36,0xc5,0x2b,0xd9,0x98,0x77,0x53,0x35,0xaf,0x03,0x39,0x55,0x35,0x7d,0x75,0xdc,0x6c,0xfd,0xde,0x8f,0xfe,0xee,0x78,0x28}},
        {0x3C60150,64,{0xc9,0x88,0x34,0xe7,0xc7,0x41,0x7f,0x2c,0x57,0xfd,0xa0,0x46,0x44,0x42,0x98,0xc0,0x58,0xbe,0x71,0x92,0xc3,0xec,0x64,0x39,0x00,0x54,0x9c,0xa5,0x51,0xae,0x7f,0xbc}},
        {0x3D354D0,32,{0xd9,0x90,0x9d,0x50,0x73,0x65,0x99,0x4a,0x63,0x45,0xb0,0x96,0x3d,0xd5,0xee,0xb6,0x41,0xa2,0x99,0xa6,0x9a,0x16,0xa5,0x9f,0x18,0x0b,0x6d,0x92,0x2a,0xb1,0xbe,0xd4}},
        {0x411C4B0,149,{0x33,0xff,0x6c,0x9e,0x70,0x20,0x37,0x07,0x85,0xfe,0x43,0x00,0x81,0xed,0xad,0xde,0x61,0x60,0x0f,0x4f,0xc5,0xcf,0x62,0x8f,0x7b,0x0a,0x43,0x93,0xea,0xf1,0xde,0x82}},
        {0x4122EE0,540,{0x1e,0xbe,0x1a,0x31,0xc4,0xf0,0x9f,0x1c,0x93,0x2f,0xe8,0x3a,0x01,0x80,0xd5,0xf6,0xe1,0xb5,0x76,0xd9,0x07,0x39,0x4f,0x6e,0xb7,0xd1,0xef,0x1c,0x1a,0xc2,0xc3,0x0a}},
        {0x411BC20,150,{0xf9,0x2d,0x27,0x53,0x78,0x7d,0x32,0xee,0xa6,0x99,0xec,0x76,0x18,0xd7,0xac,0x51,0x1c,0xbe,0x58,0x0a,0x2b,0x89,0x1f,0xd6,0x3d,0xe8,0x95,0xe8,0x4f,0x6f,0xde,0x08}},
        {0x4D6C910,8,{0xcb,0x1f,0xe0,0x86,0x5a,0x2b,0x4d,0xea,0xc1,0x1d,0x61,0xcf,0xb8,0x21,0xa6,0xaa,0x07,0xcc,0x03,0x75,0xbb,0xc4,0x5e,0x79,0x29,0x56,0x58,0x68,0xa3,0x65,0x19,0xc3}},
        {0x4D94BA0,12,{0x71,0x8f,0xca,0x5c,0x59,0xea,0x96,0xf6,0x1e,0xca,0x69,0x60,0x54,0xf5,0x5d,0x5c,0x39,0x06,0x80,0xe4,0x0a,0xfb,0x97,0xb7,0x36,0xcc,0x55,0x79,0x45,0x97,0x8f,0xed}},
        {0xBCC2F0,33,{0x33,0x0a,0x91,0x5e,0x12,0xa2,0x69,0xb0,0x1b,0xf2,0x4b,0x76,0xcf,0xe8,0x08,0xd2,0xd0,0x5e,0xea,0xad,0xe1,0x15,0xd4,0xf3,0xb6,0x0d,0xf5,0xd6,0xd9,0x0e,0x9d,0xd2}},
        {0x16BC870,103,{0x8c,0xba,0x62,0xec,0x91,0x92,0xbe,0xf0,0x9d,0xb6,0x82,0xd9,0x26,0x1d,0x3c,0xd5,0x4d,0xeb,0x44,0x4c,0x77,0x99,0xe0,0xbf,0x4e,0x74,0x3a,0xfb,0x09,0x91,0x3f,0xd1}},
        {0x39CFB50,140,{0x08,0x91,0xd2,0xc9,0x6d,0xde,0x9f,0x39,0x9f,0xfd,0xdc,0xb8,0xb9,0x95,0xb4,0x5d,0xde,0x51,0xac,0x3a,0x8b,0xd1,0xbd,0x29,0x9c,0xd1,0x19,0x6f,0xa4,0xd2,0xe6,0xf1}},
    };
    unsigned char bytes[4677],digest[32];
    for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++) {
        SIZE_T got=0;
        if(!ReadProcessMemory(GetCurrentProcess(),(void *)(gf_image+contracts[i].rva),bytes,contracts[i].bytes,&got) ||
           got!=contracts[i].bytes)return 0;
        auth_sha256(bytes,contracts[i].bytes,digest);
        if(memcmp(digest,contracts[i].digest,32))return 0;
    }
    static const uintptr_t provider_methods[]={0xa77650,0x16a7b00,0x16c73d0,0x16cc2c0,0x16c73c0,0x16cc2a0,0x16a8780,0x16aa8a0,0x16c76c0,0x16cc6b0,0x16c7720,0x16cc6e0,0x16c7710,0x16cc6d0,0x16c7ca0,0x16cd1c0,0x16c7c90,0x16cd1b0,0x16c7cf0,0x16cd230,0x16c7ce0,0x16cd210,0x16c7310,0x16cc1c0,0x16c7300,0x16cc1a0,0x16c7340,0x16cc200,0x16c7350,0x16cc220,0x16c73e0,0x16cc2e0,0x16c73f0,0x16cc300,0x16c7760,0x16cc710,0x16c7770,0x16cc730,0x16c7440,0x16cc360,0x16a86a0,0x16aa750,0x16c7630,0x16cc5c0,0x6cf010,0x16c7640,0x16cc5e0,0x16c7680,0x16cc640,0x16c7690,0x16cc660,0x16c7670,0x16cc620,0x16c76b0,0x16cc690,0x16c74b0,0x16cc3f0,0x16c72f0,0x16cc180,0x16c74c0,0x16cc410,0x16c74d0,0x16cc430,0x16c74e0,0x16cc450,0x16c74f0,0x16cc470,0x16c7450,0x16cc380,0x16c7460,0x16cc3a0,0x16c72d0,0x16cc140,0x16c72e0,0x16cc160,0x16c7500,0x16cc490,0x16c7510,0x16cc4b0,0x16c72c0,0x16cc120,0x16c7660,0x16cc600,0x1006060,0x16c7320,0x16cc1e0,0x1006230,0x16c7cb0,0x16cd1d0,0x16c7cd0,0x16cd1f0,0x1006020,0x16c7780,0x16cc750,0x16c72b0};
    for(unsigned i=0;i<sizeof(provider_methods)/sizeof(*provider_methods);i++) {
        uint64_t word=0;
        if(!gf_word(NULL,gf_image+0x64D0F88+i*8,&word) || word!=gf_image+provider_methods[i])return 0;
    }
    static const uintptr_t slots[][2]={
        {0x7043360+0x570,0x4D94BA0},{0x7043360+0x5C0,0x4D6C910},
        {0x6E4A060,0x42A4B90},{0x6E4A0D8,0x40F15F0},{0x6E4A0F0,0x42B1730},
        {0x6C94B80,0xBB41F0}
    };
    for(unsigned i=0;i<sizeof(slots)/sizeof(*slots);i++) {
        uint64_t word=0;
        if(!gf_word(NULL,gf_image+slots[i][0],&word) || word!=gf_image+slots[i][1])return 0;
    }
    if(!gf_clone_guard())return 0;
    gcf_function_table[0]=gcf_function_table[1]=(uintptr_t)gcf_copy;
    gcf_function_table[2]=(uintptr_t)gcf_invoke;
    gcf_function_table[3]=(uintptr_t)gcf_type;
    gcf_function_table[4]=(uintptr_t)gcf_destroy;
    checked=1;return 1;
#endif
}
