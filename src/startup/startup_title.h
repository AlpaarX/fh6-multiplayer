#pragma once
/* External, read-only title observation. Caller validates the supported image
 * and foreground window; this header never sends input or invokes game code. */
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include "accounts/account_bar_locator.h"
enum { STARTUP_TITLE_ABSENT=0,STARTUP_TITLE_PRESS_START=1,
       STARTUP_TITLE_MENU_UNKNOWN=2,STARTUP_TITLE_WAITING=3,STARTUP_TITLE_CONTINUE=4 };
typedef struct {
    uintptr_t page,collection,collection_type,first_item,first_item_type,first_label,label_type;
    uint32_t state,active,press_flag,phase,menu_count,count_known,first_command,command_known;
    int32_t selected_index;
    uint32_t selected_known,error;
} StartupTitleState;
typedef struct {HANDLE process;} StartupTitleReader;
static int startup_title_bytes(StartupTitleReader *r,uintptr_t at,void *out,SIZE_T bytes)
{
    SIZE_T got=0;
    return at>=0x10000 && at<UINT64_C(0x800000000000) && at<=UINTPTR_MAX-bytes &&
        ReadProcessMemory(r->process,(void *)at,out,bytes,&got) && got==bytes;
}
static int startup_title_word(void *context,uintptr_t at,uint64_t *out)
{return startup_title_bytes(context,at,out,8);}
static int startup_title_q(StartupTitleReader *r,uintptr_t at,uintptr_t *out)
{return startup_title_bytes(r,at,out,8);}
static int startup_title_sample(StartupTitleReader *reader,uintptr_t image,StartupTitleState *out)
{
    memset(out,0,sizeof(*out));out->selected_index=-1;
    AccountBarSearch *search=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*search));
    if(!search){out->error=1;return 0;}
    search->base=image;search->read=startup_title_word;search->context=reader;
    search->garage=1;search->page_type=0x713E160;
    int found=account_bar_locate(search),failed=search->failed;
    uintptr_t page=search->bar;HeapFree(GetProcessHeap(),0,search);
    if(failed){out->error=2;return 0;}
    if(!found)return 1;
    uintptr_t type=0;unsigned char active=0,pressed=0;
    if(!startup_title_q(reader,page,&type) || type!=image+0x713E160 ||
       !startup_title_bytes(reader,page+0x3E1,&active,1) ||
       !startup_title_bytes(reader,page+0x514,&pressed,1) || active>1 || pressed>1 ||
       !startup_title_bytes(reader,page+0x4F8,&out->phase,4) ||
       !startup_title_q(reader,page+0x4C8,&out->collection)){out->error=3;return 0;}
    out->page=page;out->active=active;out->press_flag=pressed;
    out->state=active ? STARTUP_TITLE_WAITING:STARTUP_TITLE_ABSENT;
    /* +514 is native user readiness, not proof a Return was sent. The live
     * title advanced phase0 -> phase5 while this byte remained1. */
    if(!out->collection){if(active&&pressed&&out->phase==0)out->state=STARTUP_TITLE_PRESS_START;return 1;}
    if(!startup_title_q(reader,out->collection,&out->collection_type)){out->error=4;return 0;}
    if(active)out->state=STARTUP_TITLE_MENU_UNKNOWN;
    /* Native52442C0 creates this collection and appends enum0..3 items;
     * native4EB450/4DAC00 prove the backing count/array path. These values
     * remain diagnostic unless the selected native dependency value below
     * proves that the actual current selection is command0 (Continue). */
    if(out->collection_type==image+0x6E26E30){
        uintptr_t list=0,storage=0,array=0;
        if(!startup_title_q(reader,out->collection+0x48,&list) ||
           !startup_title_q(reader,list,&type) || type!=image+0x6E27BB0 ||
           !startup_title_bytes(reader,list+0x28,&out->menu_count,4) || out->menu_count>16){out->error=5;return 0;}
        out->count_known=1;
        if(out->menu_count){
            if(!startup_title_q(reader,list+0x20,&storage) ||
               !startup_title_q(reader,storage,&type) || type!=image+0x6E27C60 ||
               !startup_title_q(reader,storage+0x20,&array) ||
               !startup_title_q(reader,array,&out->first_item) ||
               !startup_title_q(reader,out->first_item,&out->first_item_type)){out->error=6;return 0;}
            if(out->first_item_type==image+0x6D44A70){
                if(!startup_title_bytes(reader,out->first_item+0x48,&out->first_command,4) ||
                   !startup_title_q(reader,out->first_item+0x50,&out->first_label)){out->error=7;return 0;}
                out->command_known=out->first_command<=3;
                if(out->first_label&&!startup_title_q(reader,out->first_label,&out->label_type)){out->error=7;return 0;}
            }
        }
    }
    if(active && pressed && out->phase==5 && out->count_known && out->menu_count>=3 &&
       out->command_known && out->first_command==0){
        uintptr_t dp=0,entries=0,value=0;uint16_t property_index=0;uint32_t packed_count=0;
        if(!startup_title_q(reader,image+0xAB706D0,&dp) ||
           !startup_title_q(reader,dp,&type) || type!=image+0x6D8B710 ||
           !startup_title_q(reader,dp+0x38,&type) || type!=image+0x6C2AA18 ||
           !startup_title_bytes(reader,dp+0x80,&property_index,2) ||
           !startup_title_q(reader,page+0x38,&entries) ||
           !startup_title_bytes(reader,page+0x44,&packed_count,4)){out->error=9;return 0;}
        /* Exact3CEFBE0/524E8A0 contract: ten-bit effective-value count,
         * sixteen-byte entries, propertyWORD+4, boxed Int32 at value+20.
         * Accept only an unmodified local value (flags0xB); expressions and
         * other native value sources remain unverified rather than guessed. */
        unsigned matches=0;
        for(unsigned i=0;i<(packed_count&0x3FF);i++){
            struct {uint16_t flags,reserved,index,pad;uintptr_t value;} entry;
            if(!startup_title_bytes(reader,entries+(uintptr_t)i*16,&entry,16)){out->error=9;return 0;}
            if(entry.index==property_index){
                if(++matches>1 || entry.flags!=0xB)return 1;
                value=entry.value;
            }
        }
        if(matches==1 && startup_title_q(reader,value,&type) && type==image+0x63FFCA8 &&
           startup_title_bytes(reader,value+0x20,&out->selected_index,4)){
            out->selected_known=1;
            if(out->selected_index==0)out->state=STARTUP_TITLE_CONTINUE;
        }
    }
    return 1;
}
/* Two identical typed snapshots are required. Missing/incomplete/transitioning
 * pages never establish either startup input stage. */
static int startup_title_probe(HANDLE process,uintptr_t image,StartupTitleState *out)
{
    StartupTitleReader reader={process};StartupTitleState second;
    if(!startup_title_sample(&reader,image,out))return 0;
    if(!startup_title_sample(&reader,image,&second)){*out=second;return 0;}
    if(memcmp(out,&second,sizeof(second))){memset(out,0,sizeof(*out));out->selected_index=-1;out->error=8;return 0;}
    return 1;
}
