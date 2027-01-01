#include <assert.h>
#include <stdio.h>
#include "accounts/account_view.h"
int main(void)
{
    AccountView v={0};unsigned char session[16]={1},room[16]={2},key[32]={3},id[16]={4},cap[32],player[32];
    account_credentials(id,key,room,cap,player);
    unsigned char cap2[32],player2[32];key[0]=5;account_credentials(id,key,room,cap2,player2);
    assert(memcmp(cap,cap2,32) && !memcmp(player,player2,32));
    AccountSnapshot s={.schema=1,.revision=1,.credits=500,.xp=2500,.level=3,.xp_per_level=1000,.name="Server Driver"};
    const char *hex="0123456789abcdef";for(unsigned i=0;i<32;i++) { s.account[i*2]=hex[player[i]>>4];s.account[i*2+1]=hex[player[i]&15]; }
    assert(account_view_begin(&v,session,room,s.account));
    assert(account_view_offer(&v,v.generation,session,&s,100));AccountViewTicket old=account_view_ticket(&v);
    assert(account_view_current(&v,&old,100));assert(!account_view_current(&v,&old,2101));
    AccountSnapshot forged=s;forged.credits=999999;
    assert(!account_view_offer(&v,v.generation,session,&forged,101));assert(v.snapshot.credits==500);
    s.revision=2;s.credits=200;assert(account_view_offer(&v,v.generation,session,&s,102));
    assert(!account_view_current(&v,&old,102));old=account_view_ticket(&v);
    account_view_leave(&v);assert(!account_view_current(&v,&old,102));
    assert(!account_view_offer(&v,v.generation,session,&s,103));
    session[0]=6;assert(account_view_begin(&v,session,room,s.account));
    assert(!account_view_offer(&v,old.generation,old.session,&s,104));
    s.revision=1;assert(account_view_offer(&v,v.generation,session,&s,105));
    assert(!account_view_current(&v,&old,105));
    assert(!account_view_offer(&v,v.generation,session,&s,104));
    s.level=400;assert(!account_snapshot_valid(&s));s.level=3;
    strcpy(s.name,"[HIGHLIGHT:Admin]");assert(!account_snapshot_valid(&s));
    strcpy(s.name,"\xe3\x83\xac\xe3\x83\xbc\xe3\x82\xb5\xe3\x83\xbc 7");assert(account_snapshot_valid(&s));
    strcpy(s.name,"\xe2\x80\xae" "Admin");assert(!account_snapshot_valid(&s));
    strcpy(s.name,"\xc0\xaf");assert(!account_snapshot_valid(&s));
    puts("account view: stale-session/revision, expiry, identity, key rotation and safe display PASS");return 0;
}
