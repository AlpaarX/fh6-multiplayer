#pragma once
/* Fixed, typed subscription path to an existing bar. No heap scan, values,
 * native calls, or network-supplied addresses. Execute on the owning UI/main
 * thread; the caller must establish that lifetime/serialization contract. */
#include <stdint.h>
#include <stddef.h>
enum { ACCOUNT_BAR_WORDS=4096 };
typedef int (*AccountBarRead)(void *,uintptr_t,uint64_t *);
typedef struct {
    AccountBarRead read;void *context;uintptr_t base,bar,service;
    unsigned words,failed,owners,garage;
    uintptr_t page_type; /* Optional exact generic-page type; garage default. */
    struct { uintptr_t address;uint64_t value; } sampled[ACCOUNT_BAR_WORDS];
} AccountBarSearch;
static int account_bar_address(uint64_t p) { return p>=0x10000 && p<UINT64_C(0x800000000000) && !(p&7); }
static uint64_t account_bar_word(AccountBarSearch *s,uintptr_t at)
{
    if(s->failed)return 0;
    if(!account_bar_address(at)) { s->failed=1;return 0; }
    for(unsigned i=0;i<s->words;i++)if(s->sampled[i].address==at)return s->sampled[i].value;
    uint64_t value=0;
    if(s->words==ACCOUNT_BAR_WORDS || !s->read(s->context,at,&value)) { s->failed=1;return 0; }
    s->sampled[s->words].address=at;s->sampled[s->words++].value=value;return value;
}
static uintptr_t account_bar_pointer(AccountBarSearch *s,uintptr_t at)
{
    uint64_t value=account_bar_word(s,at);
    if(value && !account_bar_address(value)) { s->failed=1;return 0; }
    return (uintptr_t)value;
}
static unsigned account_bar_vector(AccountBarSearch *s,uintptr_t at,unsigned limit,uintptr_t *start)
{
    uintptr_t a=account_bar_pointer(s,at),b=account_bar_pointer(s,at+8),c=account_bar_pointer(s,at+16);
    *start=a;if(!a && !b && !c)return 0;
    if(!a || b<a || c<b || (b-a)/8>limit || (c-a)/8>(uint64_t)limit*4) { s->failed=1;return 0; }
    return (unsigned)((b-a)/8);
}
static void account_bar_callback(AccountBarSearch *s,uintptr_t value)
{
    for(unsigned depth=0;value && depth<6 && !s->failed;depth++) {
        uint64_t vt=account_bar_pointer(s,value)-s->base;unsigned offset;
        if(s->garage && vt==0x707CEA8) {
            uintptr_t page=account_bar_pointer(s,value+8);
            if(!page)return;
            /* This callback serves every generic page. Only inspect fields of
             * the exact garage type; other live pages are expected here. */
            if(account_bar_pointer(s,page)!=s->base+(s->page_type ? s->page_type:0x7043360))return;
            uintptr_t owner=account_bar_pointer(s,page+0x470);
            uintptr_t control=account_bar_pointer(s,page+0x478);
            if(!owner || !control || owner!=control+0x10 ||
               account_bar_pointer(s,owner)!=s->base+0x6C16B58 ||
               account_bar_pointer(s,control)!=s->base+0x6C174B0 ||
               account_bar_pointer(s,owner+8)!=s->service) { s->failed=1;return; }
            if(!s->bar) { s->bar=page;s->owners=1; }
            else if(s->bar!=page) { s->owners=2;s->failed=1; }
            return;
        }
        if(vt==0x6D41870 || vt==0x6D418A8) {
            if(s->garage)return;
            uintptr_t bar=account_bar_pointer(s,value+8);
            if(!bar || account_bar_pointer(s,bar)!=s->base+0x6D3B310) { s->failed=1;return; }
            uintptr_t handle=account_bar_pointer(s,bar+0xF0),owner=account_bar_pointer(s,handle);
            if(!handle || !owner || account_bar_pointer(s,owner)!=s->base+0x6C16B58 ||
               account_bar_pointer(s,owner+8)!=s->service) { s->failed=1;return; }
            if(!s->bar) { s->bar=bar;s->owners=1; }
            else if(s->bar!=bar) { s->owners=2;s->failed=1; }
            return;
        }
        if(vt==0x6E19140 || vt==0x6E19A80)offset=0x40;
        else if(vt==0x6C178A0 || vt==0x6C17868)offset=0x78;
        else return;
        uintptr_t next=account_bar_pointer(s,value+offset);
        if(next==value) { s->failed=1;return; }value=next;
    }
    /* Exhaustion is an incomplete scan, not evidence that no page exists.
     * In particular, a multi-node wrapper cycle must never prove detachment. */
    if(value && !s->failed)s->failed=1;
}
static int account_bar_locate(AccountBarSearch *s)
{
    uintptr_t singleton=account_bar_pointer(s,s->base+0xA882A18);
    s->service=account_bar_pointer(s,singleton+8);
    uintptr_t registry=account_bar_pointer(s,s->service+0x148),events=0,buckets=0;
    unsigned event_count=account_bar_vector(s,registry+0x90,8192,&events);
    unsigned bucket_words=account_bar_vector(s,registry+0x68,131072,&buckets);
    uint64_t mask=account_bar_word(s,registry+0x80);uintptr_t head=account_bar_pointer(s,registry+0x58);
    if(!singleton || !s->service || !registry || !head || mask>65535 || (mask&(mask+1)) || bucket_words!=2*(mask+1))s->failed=1;
    for(unsigned literal=0;literal<(s->garage ? 1u:2u) && !s->failed;literal++) {
        uint64_t key=account_bar_word(s,s->base+(s->garage ? 0x706D100:0x6D38988+literal*8));
        uintptr_t bucket=buckets+(key&mask)*16,first=account_bar_pointer(s,bucket),node=account_bar_pointer(s,bucket+8);
        for(unsigned chain=0;node && node!=head && chain<128 && !s->failed;chain++) {
            if(account_bar_word(s,node+0x10)==key) {
                /* Native event-slot index is32bit. The upper half of this
                 * aligned read is padding, not part of the index. */
                uint32_t index=(uint32_t)account_bar_word(s,node+0x18);
                if(index>=event_count) { s->failed=1;break; }
                uintptr_t event=account_bar_pointer(s,events+(uintptr_t)index*8),groups=0;
                if(!event)break;
                unsigned group_count=account_bar_vector(s,event+0x50,512,&groups);
                for(unsigned i=0;i<group_count && !s->failed;i++) {
                    uintptr_t group=account_bar_pointer(s,groups+i*8),callbacks=0;if(!group)continue;
                    unsigned count=account_bar_vector(s,group+0x38,512,&callbacks);
                    for(unsigned j=0;j<count && !s->failed;j++)account_bar_callback(s,account_bar_pointer(s,callbacks+j*8));
                }
                break;
            }
            if(node==first)break;
            node=account_bar_pointer(s,node+8);
            if(chain==127)s->failed=1;
        }
    }
    for(unsigned i=0;i<s->words && !s->failed;i++) {
        uint64_t current;if(!s->read(s->context,s->sampled[i].address,&current) || current!=s->sampled[i].value)s->failed=1;
    }
    return !s->failed && s->owners==1;
}
