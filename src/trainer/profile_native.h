#pragma once
#include <stdint.h>
#define PROFILE_ABI __attribute__((ms_abi))
typedef uint32_t (PROFILE_ABI *TrainerCreditGet)(void *);
typedef void (PROFILE_ABI *TrainerCreditSet)(void *,uint32_t);
typedef struct {
    uint64_t profile_vt,map_vt,value_vt;
    TrainerCreditGet get;TrainerCreditSet set;
} TrainerProfileApi;
#define TP_AT(p,t,o) (*(t *)((unsigned char *)(uintptr_t)(p)+(o)))
static inline uint64_t trainer_profile_member(uint64_t map,uint64_t map_vt,uint64_t value_vt,const char *name,unsigned length)
{
    if(!map || TP_AT(map,uint64_t,0)!=map_vt)return 0;
    uint64_t head=TP_AT(map,uint64_t,8),count=TP_AT(map,uint64_t,16);
    if(!head || count>8192 || !TP_AT(head,unsigned char,25))return 0;
    uint64_t stack[64];unsigned pending=0,visited=0;uint64_t node=TP_AT(head,uint64_t,8);
    while(node!=head || pending) {
        while(node!=head) {
            if(node<0x10000 || node>=0x800000000000ULL || pending==64 || ++visited>count)return 0;
            if(TP_AT(node,unsigned char,25))return 0;
            stack[pending++]=node;node=TP_AT(node,uint64_t,0);
        }
        node=stack[--pending];int match=1;
        for(unsigned i=0;i<length;i++)if(TP_AT(node,char,36+i)!=name[i])match=0;
        if(match && !TP_AT(node,char,36+length) && TP_AT(node,uint64_t,0x70)==value_vt)return node+0x70;
        node=TP_AT(node,uint64_t,16);
    }
    return 0;
}
static inline uint64_t trainer_profile_credit_cell(uint64_t profile,const TrainerProfileApi *api,uint64_t *context)
{
    if(!profile || TP_AT(profile,uint64_t,0)!=api->profile_vt || TP_AT(profile,unsigned char,0x88)!=1)return 0;
    uint64_t root=TP_AT(profile,uint64_t,0x58);
    uint64_t main=trainer_profile_member(root,api->map_vt,api->value_vt,"Main",4);
    if(!main || TP_AT(main,uint32_t,16)!=15)return 0;
    uint64_t credits=trainer_profile_member(TP_AT(main,uint64_t,8),api->map_vt,api->value_vt,"Credits",7);
    if(!credits || TP_AT(credits,uint32_t,16)!=17)return 0;
    uint64_t cell=TP_AT(credits,uint64_t,8);
    if(!cell || !TP_AT(cell,uint64_t,8))return 0;
    *context=credits;return cell;
}
#undef TP_AT
