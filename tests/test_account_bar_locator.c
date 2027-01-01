#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "accounts/account_bar_locator.h"
#include "account_bar_memory_fixture.h"
static void replace(uintptr_t at,uint64_t value)
{ for(unsigned i=0;i<words;i++)if(memory[i].address==at) { memory[i].value=value;return; }put(at,value); }
static void garage_fixture(uintptr_t base)
{
    fixture(base,0xD0000);put(base+0x706D100,0x10);
    replace(0xC0000,base+0x707CEA8);replace(0xD0000,base+0x7043360);
    put(0xD0470,0xF0000);put(0xD0478,0xEFFF0);put(0xEFFF0,base+0x6C174B0);
}
static void reset(AccountBarSearch *s,uintptr_t base,unsigned garage)
{ memset(s,0,sizeof(*s));s->base=base;s->read=read_word;s->garage=garage; }
int main(void)
{
    uintptr_t base=UINT64_C(0x140000000);fixture(base,0xD0000);
    AccountBarSearch *s=calloc(1,sizeof(*s));assert(s);s->base=base;s->read=read_word;
    assert(account_bar_locate(s) && s->bar==0xD0000 && s->owners==1);
    for(unsigned i=0;i<s->words;i++)assert(s->sampled[i].address!=0xD0080 && s->sampled[i].address!=0xD0078);
    memory[words-1].value=0x20008;memset(s,0,sizeof(*s));s->base=base;s->read=read_word;
    assert(!account_bar_locate(s));
    fixture(base,0xD0000);replace(0x130018,UINT64_C(0xABCDEF1200000000));reset(s,base,0);
    assert(account_bar_locate(s) && s->bar==0xD0000);
    replace(0x130018,UINT64_C(0xABCDEF1200000001));reset(s,base,0);assert(!account_bar_locate(s));
    garage_fixture(base);reset(s,base,1);
    assert(account_bar_locate(s) && s->bar==0xD0000 && s->owners==1);
    for(unsigned i=0;i<s->words;i++)assert(s->sampled[i].address!=0xD04C8 && s->sampled[i].address!=0xD04D0);
    replace(0xD0478,0xEFFF8);reset(s,base,1);assert(!account_bar_locate(s));
    garage_fixture(base);replace(0xF0008,0x20008);reset(s,base,1);assert(!account_bar_locate(s));
    garage_fixture(base);replace(0xD0000,base+0x70384C0);reset(s,base,1);
    assert(!account_bar_locate(s) && !s->failed && !s->owners);
    for(unsigned i=0;i<s->words;i++)assert(s->sampled[i].address!=0xD0470);
    garage_fixture(base);replace(0xA0040,0x90000);reset(s,base,1);
    assert(!account_bar_locate(s) && s->failed && !s->owners);
    garage_fixture(base);replace(0x50050,0);replace(0x50058,0);replace(0x50060,0);reset(s,base,1);
    assert(!account_bar_locate(s) && !s->failed && !s->owners);
    free(s);
    puts("account bar locator: typed event IDs/wrappers/owner identity, bounded structural reads and no UI value reads PASS");return 0;
}
