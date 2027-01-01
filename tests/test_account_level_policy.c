#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "accounts/account_level_policy.h"
static unsigned char memory[0x40000];
static const uintptr_t base=UINT64_C(0x140000000);
static void u64(unsigned at,uint64_t value) { memcpy(memory+at,&value,8); }
static void u32(unsigned at,uint32_t value) { memcpy(memory+at,&value,4); }
static int read_policy(void *context,uintptr_t at,void *out,unsigned bytes)
{
    (void)context;
    if(at==base+0xA810C20 && bytes==16) { uint64_t roots[2]={0x10000,0x100A0};memcpy(out,roots,16);return 1; }
    if(at>sizeof(memory) || bytes>sizeof(memory)-at)return 0;
    memcpy(out,memory+at,bytes);return 1;
}
static void fixture(void)
{
    memset(memory,0,sizeof(memory));u32(0x10004,0);u32(0x10008,0);u64(0x10010,0x20000);u64(0x10018,0x2003C);
    u32(0x10054,1);u32(0x10058,50000);u64(0x10060,0x30000);u64(0x10068,0x30028);
    for(unsigned i=0;i<3;i++) { u32(0x20004+i*20,i+1);u32(0x20008+i*20,i*15000); }
    u32(0x30004,1);u32(0x30008,50000);u32(0x30018,4);u32(0x3001C,70000);
    /* Each native segment's displayed levels must be consecutive. */
    u32(0x30004,3);
}
int main(void)
{
    AccountLevelPolicy *p=calloc(1,sizeof(*p));assert(p);fixture();assert(account_level_policy_read(p,read_policy,NULL,base));
    assert(p->rows==5 && p->tiers==2 && p->maximum_level==4);
    AccountSnapshot s={.schema=1,.revision=1,.credits=0,.xp=2200,.level=3,.xp_per_level=1000,.name="Server Racer"};
    memset(s.account,'a',64);uint32_t input;
    assert(account_level_policy_input(p,&s,&input) && input==34000); /* 20% through [30000,50000). */
    assert(p->levels[3].prestige==0);s.xp=3000;s.level=4;
    assert(account_level_policy_input(p,&s,&input) && input==70000);
    s.xp=9000;s.level=10;assert(!account_level_policy_input(p,&s,&input));
    u32(0x2001C,0);assert(!account_level_policy_read(p,read_policy,NULL,base));
    free(p);puts("account level policy: exact public strides, native tier mapping, fraction, bounds and no native table writes PASS");return 0;
}
