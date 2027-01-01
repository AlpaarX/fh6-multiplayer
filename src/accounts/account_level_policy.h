#pragma once
/* Public game progression data only. The server level/XP remain authoritative;
 * this maps the level badge's input into the game's existing display units.
 * Never modify the native tables, converters, boxed-value vtables or a save. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "accounts/account_view.h"
enum { ACCOUNT_NATIVE_LEVELS=8192,ACCOUNT_NATIVE_TIERS=256,ACCOUNT_NATIVE_ROWS=16384 };
typedef int (*AccountLevelRead)(void *,uintptr_t,void *,unsigned);
typedef struct { uint32_t minimum_xp,prestige;uint64_t end_exclusive; } AccountLevelRange;
typedef struct {
    uintptr_t begin,end;
    uint32_t tiers,rows,maximum_level;
    AccountLevelRange levels[ACCOUNT_NATIVE_LEVELS];
} AccountLevelPolicy;
static int account_policy_pointer(uintptr_t p) { return p>=0x10000 && p<UINT64_C(0x800000000000) && !(p&7); }
static int account_level_policy_read(AccountLevelPolicy *out,AccountLevelRead read,void *context,uintptr_t base)
{
    memset(out,0,sizeof(*out));uint64_t root[2];
    if(!read(context,base+0xA810C20,root,16) || !account_policy_pointer(root[0]) || root[1]<root[0] ||
       (root[1]-root[0])%80 || !(root[1]-root[0]) || (root[1]-root[0])/80>ACCOUNT_NATIVE_TIERS)return 0;
    out->begin=(uintptr_t)root[0];out->end=(uintptr_t)root[1];out->tiers=(uint32_t)((root[1]-root[0])/80);
    uint32_t previous_tier=0,previous_prestige=0;uint64_t previous_end=0;
    for(unsigned t=0;t<out->tiers;t++) {
        uintptr_t tier=out->begin+(uintptr_t)t*80;uint32_t record[2];uint64_t span[2];
        if(!read(context,tier+4,record,8) || !read(context,tier+0x10,span,16) ||
           (!t && (record[0] || record[1])) || (t && (record[1]<=previous_tier || record[0]<previous_prestige)) ||
           !account_policy_pointer(span[0]) || span[1]<span[0] || (span[1]-span[0])%20 ||
           !(span[1]-span[0]) || (span[1]-span[0])/20>ACCOUNT_NATIVE_LEVELS)return 0;
        unsigned count=(unsigned)((span[1]-span[0])/20);
        if(count>ACCOUNT_NATIVE_ROWS-out->rows)return 0;out->rows+=count;
        uint32_t next_tier=0;
        if(t+1<out->tiers && (!read(context,tier+80+8,&next_tier,4) || next_tier<=record[1]))return 0;
        uint32_t previous_level=0,previous_xp=0;
        for(unsigned i=0;i<count;i++) {
            uintptr_t at=(uintptr_t)span[0]+(uintptr_t)i*20;uint32_t row[2],next;
            if(!read(context,at+4,row,8) || row[0]>=ACCOUNT_NATIVE_LEVELS || row[1]<record[1] ||
               (!t && !i && (row[0]>1 || row[1])) ||
               (i && (row[0]!=previous_level+1 || row[1]<=previous_xp)) ||
               (!i && t && row[1]<previous_end))return 0;
            uint64_t end=UINT64_C(0x100000000);
            if(i+1<count) { if(!read(context,at+20+8,&next,4))return 0;end=next; }
            else if(t+1<out->tiers)end=next_tier;
            if(end<=row[1])return 0;
            /* Prefer the earliest native presentation of this displayed level.
             * Later prestige cycles may contain the same level number. */
            AccountLevelRange *entry=&out->levels[row[0]];
            if(!entry->end_exclusive)*entry=(AccountLevelRange){.minimum_xp=row[1],.prestige=record[0],.end_exclusive=end};
            if(row[0]>out->maximum_level)out->maximum_level=row[0];
            previous_level=row[0];previous_xp=row[1];previous_end=end;
        }
        previous_tier=record[1];previous_prestige=record[0];
    }
    return out->levels[1].end_exclusive!=0;
}
static int account_level_policy_input(const AccountLevelPolicy *policy,const AccountSnapshot *snapshot,uint32_t *out)
{
    if(!account_snapshot_valid(snapshot) || snapshot->level>=ACCOUNT_NATIVE_LEVELS)return 0;
    const AccountLevelRange *range=&policy->levels[snapshot->level];
    uint64_t end=range->end_exclusive;
    if(end>UINT64_C(0x80000000))end=UINT64_C(0x80000000); /* Existing Int32 box path. */
    if(!end || end<=range->minimum_xp)return 0;
    uint64_t fraction=snapshot->xp%snapshot->xp_per_level;
    uint64_t mapped=range->minimum_xp+(end-range->minimum_xp)*fraction/snapshot->xp_per_level;
    if(mapped>=end || mapped>INT32_MAX)return 0;*out=(uint32_t)mapped;return 1;
}
