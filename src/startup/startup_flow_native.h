#pragma once
/* Called only by the scoped native Splash Update wrapper. The caller validates
 * the supported image and launcher lease. No worker calls, synthetic input,
 * authentication/profile flags, phase writes or fabricated transition events
 * are used here. The normal action's UI-only attract-timer latch is preserved. */
#include <windows.h>
#include <stdint.h>
#include <string.h>
enum { STARTUP_FLOW_WAIT=0,STARTUP_FLOW_STARTED=1,
       STARTUP_FLOW_CONTINUED=2,STARTUP_FLOW_LOADING=3 };
typedef struct {
    uintptr_t page;
    DWORD owner_thread;
    uint32_t stage,error,phase,ready,start_calls,continue_calls;
    uint32_t active,initial_setup,blocked,benchmark_pending;
    int32_t selected_index;
    uint32_t head_read_mask,head_match_mask;
    unsigned char helper_heads[3][16];
} StartupFlowState;
static int startup_flow_read(uintptr_t at,void *out,SIZE_T bytes)
{
    SIZE_T got=0;
    return at>=0x10000 && at<UINT64_C(0x800000000000) &&
        bytes<=UINT64_C(0x800000000000)-at &&
        ReadProcessMemory(GetCurrentProcess(),(void *)at,out,bytes,&got) && got==bytes;
}
static int startup_flow_q(uintptr_t at,uintptr_t *out)
{return startup_flow_read(at,out,8);}
static int startup_flow_u(uintptr_t at,uint32_t *out)
{return startup_flow_read(at,out,4);}
static int startup_flow_byte(uintptr_t at,uint32_t *out)
{unsigned char v=0;if(!startup_flow_read(at,&v,1)||v>1)return 0;*out=v;return 1;}
static int startup_flow_empty_text(uintptr_t image,uintptr_t text)
{
    uintptr_t type=0,getter=0,chars=0;unsigned char first=0,head[5];
    static const unsigned char expected[5]={0x48,0x8B,0x41,0x08,0xC3};
    if(!text)return 1;
    /* Normal pre-input652418 proves this native string's virtual+38 getter
     * returns its char pointer+8. Native524EB60 then tests strlen==0. */
    return startup_flow_q(text,&type)&&type==image+0x68F87C0&&
        startup_flow_q(type+0x38,&getter)&&getter==image+0x56A000&&
        startup_flow_read(getter,head,5)&&!memcmp(head,expected,5)&&
        startup_flow_q(text+8,&chars)&&startup_flow_read(chars,&first,1)&&first==0;
}
static int startup_flow_heads(uintptr_t image,StartupFlowState *s)
{
    static const unsigned char ready[16]={0x40,0x55,0x48,0x83,0xEC,0x40,0x80,0xB9,0x14,0x05,0,0,0,0x48,0x8B,0xE9};
    static const unsigned char start[16]={0x48,0x89,0x5C,0x24,0x10,0x55,0x56,0x57,0x48,0x81,0xEC,0xA0,0,0,0,0x48};
    static const unsigned char accept[16]={0x48,0x89,0x5C,0x24,0x20,0x55,0x56,0x57,0x48,0x83,0xEC,0x30,0x48,0x8B,0xF1,0xBF};
    const uintptr_t offsets[3]={0x52470F0,0x525FD00,0x524E8A0};
    const unsigned char *expected[3]={ready,start,accept};
    s->head_read_mask=0;s->head_match_mask=0;
    for(unsigned i=0;i<3;i++) {
        memset(s->helper_heads[i],0,16);
        if(startup_flow_read(image+offsets[i],s->helper_heads[i],16)) {
            s->head_read_mask|=1u<<i;
            if(!memcmp(s->helper_heads[i],expected[i],16))s->head_match_mask|=1u<<i;
        }
    }
    return s->head_match_mask==7;
}
/* 4CDBD0 proves map+0 head, head+8 root, node+19 nil, keyDWORD+20,
 * value+28. Native3938790 uses operator[] and inserts missing nodes; do not
 * invoke it as a guard. Any nonNULL result13C is refused, ready or pending.
 * Its known producer is the graphics benchmark/restart confirmation. */
static int startup_flow_no_benchmark(uintptr_t image,uint32_t *pending)
{
    uintptr_t manager=0,head=0,node=0,value=0;uint64_t count=0;
    *pending=0;
    if(!startup_flow_q(image+0xA9AA410,&manager)||
       !startup_flow_q(manager+0x20,&head)||
       !startup_flow_read(manager+0x28,&count,8)||count>4096||
       !startup_flow_q(head+8,&node))return 0;
    uint32_t lower=0,upper=UINT32_MAX;
    for(unsigned depth=0;depth<64;depth++) {
        unsigned char nil=0;uint32_t key=0;
        if(!startup_flow_read(node+0x19,&nil,1)||nil>1)return 0;
        if(nil)return node==head;
        if(node==head||!startup_flow_u(node+0x20,&key)||key<lower||key>upper)return 0;
        if(key==0x13C) {
            if(!startup_flow_q(node+0x28,&value))return 0;
            *pending=value!=0;return !value;
        }
        if(key>0x13C) {if(!key)return 0;upper=key-1;if(!startup_flow_q(node,&node))return 0;}
        else {if(key==UINT32_MAX)return 0;lower=key+1;if(!startup_flow_q(node+0x10,&node))return 0;}
    }
    return 0;
}
static int startup_flow_continue_selected(uintptr_t image,uintptr_t page,int32_t *selected)
{
    uintptr_t collection=0,list=0,storage=0,array=0,item=0,type=0,dp=0,entries=0,value=0;
    uint32_t count=0,command=0,packed=0;uint16_t property=0;unsigned matches=0;
    *selected=-1;
    if(!startup_flow_q(page+0x4C8,&collection)||!startup_flow_q(collection,&type)||type!=image+0x6E26E30||
       !startup_flow_q(collection+0x48,&list)||!startup_flow_q(list,&type)||type!=image+0x6E27BB0||
       !startup_flow_u(list+0x28,&count)||count<3||count>4||
       !startup_flow_q(list+0x20,&storage)||!startup_flow_q(storage,&type)||type!=image+0x6E27C60||
       !startup_flow_q(storage+0x20,&array)||!startup_flow_q(array,&item)||
       !startup_flow_q(item,&type)||type!=image+0x6D44A70||!startup_flow_u(item+0x48,&command)||command)return 0;
    if(!startup_flow_q(image+0xAB706D0,&dp)||!startup_flow_q(dp,&type)||type!=image+0x6D8B710||
       !startup_flow_q(dp+0x38,&type)||type!=image+0x6C2AA18||
       !startup_flow_read(dp+0x80,&property,2)||!startup_flow_q(page+0x38,&entries)||
       !startup_flow_u(page+0x44,&packed))return 0;
    for(unsigned i=0;i<(packed&0x3FF);i++) {
        struct {uint16_t flags,reserved,index,pad;uintptr_t value;} entry;
        if(!startup_flow_read(entries+(uintptr_t)i*16,&entry,16))return 0;
        if(entry.index==property) {
            if(++matches>1||entry.flags!=0xB)return 0;
            value=entry.value;
        }
    }
    return matches==1&&startup_flow_q(value,&type)&&type==image+0x63FFCA8&&
        startup_flow_read(value+0x20,selected,4)&&*selected==0;
}
static int startup_flow_native_string(uintptr_t at)
{
    uintptr_t chars=at;uint64_t length=0,capacity=0;unsigned char end=1;
    if(!startup_flow_read(at+0x10,&length,8)||!startup_flow_read(at+0x18,&capacity,8)||
       length>4096||length>capacity||capacity>1048576)return 0;
    if(capacity>15&&!startup_flow_q(at,&chars))return 0;
    return startup_flow_read(chars+(uintptr_t)length,&end,1)&&end==0;
}
/* Reproduce the real keyboard callback's native mismatch operation rather
 * than replacing it with a guessed byte comparison. It may normalize these
 * native strings exactly as52628A0 does; it is not a read-only predicate. */
static int startup_flow_start_context(uintptr_t image,uintptr_t page)
{
    uint32_t latch=0,blocked=0,disabled=0,alternate=0,mismatch_check=0;
    if(!startup_flow_byte(page+0x513,&latch)||
       !startup_flow_byte(page+0x6AA,&blocked)||blocked||
       !startup_flow_byte(page+0x5B4,&disabled)||disabled||
       !startup_flow_byte(image+0xA7DC0C0+0x31481,&alternate)||alternate||
       !startup_flow_byte(image+0xA7DC0C0+0x3977,&mismatch_check))return 0;
    if(mismatch_check) {
        static const unsigned char head[16]={0x48,0x89,0x5C,0x24,0x10,0x57,0x48,0x83,0xEC,0x40,0x48,0x8B,0xDA,0x48,0x8B,0xF9};
        unsigned char actual[16];
        if(!startup_flow_read(image+0x2B92580,actual,16)||memcmp(actual,head,16)||
           !startup_flow_native_string(page+0x6B8)||!startup_flow_native_string(page+0x6D8)||
           !((unsigned char (*)(void *,void *))(image+0x2B92580))((void *)(page+0x6D8),(void *)(page+0x6B8)))return 0;
    }
    return 1;
}
static int startup_flow_primary_ready(uintptr_t image)
{
    uintptr_t facade=0,type=0,list=0,node=0,player=0;uint64_t count=0;
    return startup_flow_q(image+0xA8109C8,&facade)&&startup_flow_q(facade,&type)&&type==image+0x64C5320&&
        startup_flow_read(facade+0x80,&count,8)&&count>=1&&count<=16&&
        startup_flow_q(facade+0x78,&list)&&startup_flow_q(list,&node)&&startup_flow_q(node+0x10,&player)&&
        startup_flow_q(player,&type)&&type==image+0x64C4B08;
}
/* Return1 after an actual native action,0 while waiting, -1 on a guarded
 * refusal. State stores only diagnostic addresses, never owned native refs.
 * Caller must retain the native callback/receiver lifetime until return. */
static int startup_flow_tick(uintptr_t image,void *receiver,int live,StartupFlowState *s,
                             void (*trace)(const StartupFlowState *),int (*before_continue)(void *))
{
    uintptr_t page=(uintptr_t)receiver,type=0,owner=0,control=0,service=0,error_text=0;
    if(!s)return -1;
    if(!live)return 0;
    if(s->error>=10)return -1;
    DWORD thread=GetCurrentThreadId();
    if(s->owner_thread&&s->owner_thread!=thread){s->error=1;return -1;}
    if(!startup_flow_q(page,&type)||type!=image+0x713E160||
       !startup_flow_q(page+0x470,&owner)||!startup_flow_q(page+0x478,&control)||owner!=control+0x10||
       !startup_flow_q(owner,&type)||type!=image+0x6C16B58||
       !startup_flow_q(control,&type)||type!=image+0x6C174B0||
       !startup_flow_q(image+0xA882A18,&service)||!startup_flow_q(service+8,&service)||
       !startup_flow_q(owner+8,&type)||type!=service){s->error=2;return -1;}
    if(s->page&&s->page!=page){s->error=3;return -1;}
    s->owner_thread=thread;s->page=page;s->error=0;
    if(!startup_flow_byte(page+0x3E1,&s->active)||!startup_flow_byte(page+0x514,&s->ready)||
       !startup_flow_u(page+0x4F8,&s->phase)||!startup_flow_byte(page+0x515,&s->initial_setup)||
       !startup_flow_byte(page+0x6A8,&s->blocked)){s->error=4;return -1;}
    if(!s->active)return 0;
    if(s->start_calls&&s->phase==3){s->stage=STARTUP_FLOW_LOADING;return 0;}
    if(!s->ready||s->stage>=STARTUP_FLOW_CONTINUED)return 0;
    if(!startup_flow_no_benchmark(image,&s->benchmark_pending)){s->error=5;return -1;}
    if(s->stage==STARTUP_FLOW_WAIT&&s->phase==0) {
        /* Native524EB60/523C0A0 invoke a popup for nonempty+508 text.
         * Accept onlyNULL or the observed, typed empty native string. */
        if(!startup_flow_q(page+0x508,&error_text)||
           !startup_flow_empty_text(image,error_text)){s->error=6;return -1;}
        if(!startup_flow_heads(image,s)){s->error=7;return -1;}
        if(!((unsigned char (*)(void *))(image+0x52470F0))(receiver))return 0;
        if(!startup_flow_start_context(image,page)){s->error=10;return -1;}
        /* Full native sign-in initiation, as keyboard callback52628A0 does.
         * Never call the post-sign-in525DD90 continuation on an empty profile. */
        /* Exact5262903 action protocol: suppress the title attract timer.
         * This is a UI idle latch, not a sign-in completion or profile flag. */
        *((volatile unsigned char *)receiver+0x513)=1;
        s->start_calls=1;s->stage=STARTUP_FLOW_STARTED;
        if(trace)trace(s);
        ((void (*)(void *,uint32_t))(image+0x525FD00))(receiver,0);
        if(!startup_flow_u(page+0x4F8,&s->phase))s->error=9;
        return 1;
    }
    if(s->stage==STARTUP_FLOW_STARTED&&s->phase==5) {
        if(s->initial_setup||s->blocked){s->error=8;return -1;}
        if(!startup_flow_primary_ready(image)){s->error=11;return -1;}
        if(!startup_flow_continue_selected(image,page,&s->selected_index))return 0;
        if(!startup_flow_heads(image,s)){s->error=7;return -1;}
        /* Phase five can exist before base-page/input-route readiness. Native
         * 52470F0 has no phase-zero restriction; with514 true it only evaluates
         * the scene manager, base page and page+648 input readiness predicates.
         * This general native readiness gate is a live hypothesis, not a delay. */
        s->ready=((unsigned char (*)(void *))(image+0x52470F0))(receiver)!=0;
        if(!s->ready)return 0;
        if(before_continue && !before_continue(receiver))return 0;
        s->continue_calls=1;s->stage=STARTUP_FLOW_CONTINUED;
        if(trace)trace(s);
        ((void (*)(void *))(image+0x524E8A0))(receiver);
        if(!startup_flow_u(page+0x4F8,&s->phase))s->error=9;
        else if(s->phase==3)s->stage=STARTUP_FLOW_LOADING;
        return 1;
    }
    return 0;
}
