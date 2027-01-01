#pragma once
/* Prepare an UNPUBLISHED, independent native query result for model342 Yellow
 * row. Caller owns all three sources through this call, runs on native owner,
 * and discards the private source on failure. Only existing private std::string
 * objects change; cells, tags, row pointers, database and native assets do not.
 * Do this BEFORE the row factory/UI binds the source. No live proof yet.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <string.h>
#ifndef GTC_NATIVE_ADDRESS
#define GTC_NATIVE_ADDRESS(image,rva) ((image)+(rva))
#endif
enum { GTC_MAX_COLUMNS=512,GTC_MAX_ROWS=16384,GTC_STRING_BYTES=512 };
typedef struct { uintptr_t table;uint32_t row; } GarageThumbnailTableRow;
typedef struct {
    uintptr_t table,rows,record;
    uint32_t count,model_column,big_column,small_column;
} GarageThumbnailCellLayout;
typedef struct {
    uintptr_t cell,object,characters;
    uint64_t length,capacity;
    unsigned char cell_bytes[16];
    char text[GTC_STRING_BYTES];
} GarageThumbnailCellString;
typedef struct {
    GarageThumbnailCellLayout layout[3];
    GarageThumbnailCellString strings[6];
    uint32_t assigned;
} GarageThumbnailCellEvidence;
static int gtc_read(uintptr_t at,void *out,SIZE_T bytes)
{
    SIZE_T got=0;return at>=0x10000 && at<UINT64_C(0x800000000000) && bytes<=4096 &&
        bytes<=UINT64_C(0x800000000000)-at &&
        ReadProcessMemory(GetCurrentProcess(),(void *)at,out,bytes,&got) && got==bytes;
}
static uintptr_t gtc_q(uintptr_t at)
{ uintptr_t q=0;gtc_read(at,&q,8);return q; }
static int gtc_name(uintptr_t at,const char *wanted)
{
    unsigned char value[32];uint64_t length=0,capacity=0;
    if(!gtc_read(at,value,sizeof(value)))return -1;
    memcpy(&length,value+16,8);memcpy(&capacity,value+24,8);
    if(length>capacity || capacity>65536 || length>255)return -1;
    size_t wanted_bytes=strlen(wanted);if(length!=wanted_bytes)return 0;
    uintptr_t chars=at;if(capacity>15)memcpy(&chars,value,8);
    unsigned char text[256];if(!gtc_read(chars,text,(SIZE_T)length))return -1;
    for(unsigned i=0;i<length;i++) {
        unsigned char c=text[i];if(c>='A' && c<='Z')c+=32;
        if(c!=(unsigned char)wanted[i])return 0;
    }
    return 1;
}
static int gtc_layout_model(uintptr_t image,GarageThumbnailTableRow input,uint32_t expected_model,GarageThumbnailCellLayout *out)
{
    memset(out,0,sizeof(*out));out->table=input.table;
    if(!expected_model || expected_model>1000000)return 0;
    if(gtc_q(input.table)!=image+0x6C94A30)return 0;
    uintptr_t schema=gtc_q(input.table+8),end=gtc_q(input.table+16);
    out->rows=gtc_q(input.table+0x20);uintptr_t rows_end=gtc_q(input.table+0x28);
    if(!schema || end<=schema || (end-schema)%40 || (end-schema)/40>GTC_MAX_COLUMNS ||
       !out->rows || rows_end<out->rows || (rows_end-out->rows)%8 ||
       !(out->count=(uint32_t)((rows_end-out->rows)/8)) || out->count>GTC_MAX_ROWS || input.row>=out->count)return 0;
    out->model_column=out->big_column=out->small_column=UINT32_MAX;
    for(unsigned i=0;i<(end-schema)/40;i++) {
        static const char *names[3]={"modelid","bigthumbnail","smallthumbnail"};
        uint32_t *columns[3]={&out->model_column,&out->big_column,&out->small_column};
        for(unsigned j=0;j<3;j++) {
            int match=gtc_name(schema+i*40,names[j]);if(match<0)return 0;
            if(match) { if(*columns[j]!=UINT32_MAX)return 0;*columns[j]=i; }
        }
    }
    if(out->model_column==UINT32_MAX || out->big_column==UINT32_MAX || out->small_column==UINT32_MAX)return 0;
    out->record=gtc_q(out->rows+(uintptr_t)input.row*8);unsigned char model[16];uint64_t id=0;
    if(!out->record || !gtc_read(out->record+(uintptr_t)out->model_column*16,model,16))return 0;
    memcpy(&id,model+8,8);return model[0]==2 && id==expected_model;
}
static int gtc_layout(uintptr_t image,GarageThumbnailTableRow input,GarageThumbnailCellLayout *out)
{ return gtc_layout_model(image,input,342,out); }
static int gtc_string(uintptr_t cell,GarageThumbnailCellString *out)
{
    memset(out,0,sizeof(*out));out->cell=cell;
    if(!gtc_read(cell,out->cell_bytes,16) || out->cell_bytes[0]!=4)return 0;
    memcpy(&out->object,out->cell_bytes+8,8);unsigned char value[32];
    if(!out->object || (out->object&7) || !gtc_read(out->object,value,32))return 0;
    memcpy(&out->length,value+16,8);memcpy(&out->capacity,value+24,8);
    if(out->length>=GTC_STRING_BYTES || out->length>out->capacity || out->capacity>65536 || out->capacity<15)return 0;
    out->characters=out->object;if(out->capacity>15)memcpy(&out->characters,value,8);
    return gtc_read(out->characters,out->text,(SIZE_T)out->length+1) && !out->text[out->length];
}
static int gtc_nonalias(const GarageThumbnailCellString strings[6])
{
    for(unsigned i=0;i<6;i++)for(unsigned j=0;j<i;j++)
        if(strings[i].cell==strings[j].cell || strings[i].object==strings[j].object ||
           strings[i].characters==strings[j].characters ||
           strings[i].object==strings[j].characters || strings[i].characters==strings[j].object)return 0;
    return 1;
}
static int gtc_guard(uintptr_t image)
{
#ifdef GTC_NATIVE_GUARD
    return GTC_NATIVE_GUARD(image);
#else
    static const unsigned char assign[16]={0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x57,0x48,0x83};
    static const unsigned char getter[16]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x48};
    unsigned char b[16];DWORD owner=0;
    return gtc_read(image+0xA96EEAC,&owner,4) && owner==GetCurrentThreadId() &&
        gtc_q(image+0x6C94A30+0x78)==image+0x350A990 &&
        gtc_read(image+0x429840,b,16) && !memcmp(b,assign,16) &&
        gtc_read(image+0x350A990,b,16) && !memcmp(b,getter,16);
#endif
}
/* Input0 must be a NEW query result not yet published to any native
 * record. Inputs1/2 are distinct live references to original/witness model342
 * rows. Every image string object/buffer must be pairwise independent.
 */
static int gtc_prepare_model(uintptr_t image,const GarageThumbnailTableRow input[3],uint32_t expected_model,const char *uri,GarageThumbnailCellEvidence *evidence)
{
    static const char prefix[]="game:\\media\\FH6MP_Preview\\";
    static const char live_prefix[]="game:\\media\\fh6mp_live\\";
    if(!input || !uri || !evidence || !gtc_guard(image))return 0;
    size_t length=strlen(uri);
    if(length>=GTC_STRING_BYTES ||
       !((length>sizeof(prefix)-1 && !strncmp(uri,prefix,sizeof(prefix)-1)) ||
         (length>sizeof(live_prefix)-1 && !strncmp(uri,live_prefix,sizeof(live_prefix)-1))))return 0;
    memset(evidence,0,sizeof(*evidence));
    for(unsigned i=0;i<3;i++) {
        if(!gtc_layout_model(image,input[i],expected_model,&evidence->layout[i]))return 0;
        for(unsigned j=0;j<i;j++)if(input[i].table==input[j].table ||
           evidence->layout[i].rows==evidence->layout[j].rows || evidence->layout[i].record==evidence->layout[j].record)return 0;
        uint32_t columns[2]={evidence->layout[i].big_column,evidence->layout[i].small_column};
        for(unsigned j=0;j<2;j++)if(!gtc_string(evidence->layout[i].record+(uintptr_t)columns[j]*16,&evidence->strings[i*2+j]))return 0;
    }
    if(!gtc_nonalias(evidence->strings))return 0;
    for(unsigned i=0;i<2;i++) {
        void *object=(void *)evidence->strings[i].object;
        if(((void *(*)(void *,const char *,uint64_t))GTC_NATIVE_ADDRESS(image,0x429840))(object,uri,length)!=object)return 0;
        ++evidence->assigned;
    }
    GarageThumbnailCellString after[6];
    for(unsigned i=0;i<6;i++) {
        if(!gtc_string(evidence->strings[i].cell,&after[i]) ||
           memcmp(after[i].cell_bytes,evidence->strings[i].cell_bytes,16))return 0;
        if(i<2) { if(after[i].length!=length || memcmp(after[i].text,uri,length+1))return 0; }
        else if(memcmp(&after[i],&evidence->strings[i],sizeof(after[i])))return 0;
    }
    return gtc_nonalias(after);
}
static int gtc_prepare(uintptr_t image,const GarageThumbnailTableRow input[3],const char *uri,GarageThumbnailCellEvidence *evidence)
{ return gtc_prepare_model(image,input,342,uri,evidence); }
