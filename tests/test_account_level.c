#include <assert.h>
#include <stdio.h>
#include "accounts/account_level.h"
int main(void)
{
    AccountView v={0};unsigned char session[16]={1},room[16]={2};
    AccountSnapshot s={.schema=1,.revision=1,.credits=0,.xp=2200,.level=3,.xp_per_level=1000,.name="Server Racer"};
    memset(s.account,'a',64);assert(account_view_begin(&v,session,room,s.account));
    assert(account_view_offer(&v,v.generation,session,&s,100));char text[16];
    assert(account_level_text(&v,1,1,0,100,text) && !strcmp(text,"3"));
    assert(account_level_text(&v,1,1,1,100,text) && !strcmp(text,"0"));
    assert(!account_level_text(&v,0,1,0,100,text));assert(!account_level_text(&v,1,0,0,100,text));
    assert(!account_level_text(&v,1,1,2,100,text));
    assert(account_level_text(&v,1,1,0,2101,text) && !strcmp(text,"--"));
    s.xp=INT32_MAX;s.xp_per_level=1;s.level=2147483648u;s.revision++;
    assert(account_view_offer(&v,v.generation,session,&s,2200));
    assert(account_level_text(&v,1,1,0,2200,text) && !strcmp(text,"2147483648"));
    account_view_leave(&v);assert(!account_level_text(&v,1,1,0,2200,text));
    puts("account level: server policy, owned-value scope, other players/targets, expiry and integer boundaries PASS");return 0;
}
