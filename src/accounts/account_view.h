#pragma once
/* Presentation cache only. It cannot authorize purchases or grant assets.
 * Caller serializes access; network offers and UI applies both check session. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "session/auth_crypto.h"
enum { ACCOUNT_NAME_BYTES=193, ACCOUNT_HASH_BYTES=65, ACCOUNT_VIEW_TTL=2000 };
typedef struct {
    uint64_t revision;
    uint32_t schema,credits,xp,level,xp_per_level;
    char account[ACCOUNT_HASH_BYTES],name[ACCOUNT_NAME_BYTES];
} AccountSnapshot;
typedef struct {
    uint64_t generation,updated;
    unsigned char session[16],room[16];
    char account[ACCOUNT_HASH_BYTES];
    uint32_t active,ready;
    AccountSnapshot snapshot;
} AccountView;
typedef struct { uint64_t generation,revision;unsigned char session[16]; } AccountViewTicket;
static int account_hash_valid(const char *s)
{
    for(unsigned i=0;i<64;i++)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return 0;
    return s[64]==0;
}
static int account_name_valid(const char *s)
{
    unsigned size=0,count=0;while(size<ACCOUNT_NAME_BYTES && s[size])size++;
    if(!size || size==ACCOUNT_NAME_BYTES || s[0]==' ' || s[size-1]==' ')return 0;
    for(unsigned i=0;i<size;) {
        uint32_t c=(unsigned char)s[i++],minimum=0;unsigned more=0;
        if(c<0x80) {
            if(c<32 || c==127 || c=='[' || c==']' || c=='{' || c=='}' || c=='<' || c=='>')return 0;
        } else {
            if(c>=0xc2&&c<=0xdf) { c&=31;more=1;minimum=0x80; }
            else if(c>=0xe0&&c<=0xef) { c&=15;more=2;minimum=0x800; }
            else if(c>=0xf0&&c<=0xf4) { c&=7;more=3;minimum=0x10000; }
            else return 0;
            if(i+more>size)return 0;
            while(more--) { unsigned n=(unsigned char)s[i++];if((n&0xc0)!=0x80)return 0;c=(c<<6)|(n&63); }
            if(c<minimum || c>0x10ffff || (c>=0xd800&&c<=0xdfff))return 0;
            if((c>=0x80&&c<=0x9f)||(c>=0x200b&&c<=0x200f)||(c>=0x202a&&c<=0x202e)||
               (c>=0x2060&&c<=0x206f)||c==0xfeff)return 0;
        }
        if(++count>48)return 0;
    }
    return 1;
}
static int account_snapshot_valid(const AccountSnapshot *s)
{
    return s->schema==1 && s->revision<=INT64_MAX && s->credits<=999999999 && s->xp<=INT32_MAX &&
        s->xp_per_level && s->xp_per_level<=INT32_MAX && s->level==1+s->xp/s->xp_per_level &&
        account_hash_valid(s->account) && account_name_valid(s->name);
}
static void account_credentials(const unsigned char id[16],const unsigned char key[32],const unsigned char room[16],
                                unsigned char capability[32],unsigned char player[32])
{
    static const unsigned char cap_label[]="FH6/account-capability/v1";
    static const unsigned char id_label[]="FH6/server-account/v1";
    unsigned char message[sizeof(cap_label)+32],identity[sizeof(id_label)+16];
    memcpy(message,cap_label,sizeof(cap_label));memcpy(message+sizeof(cap_label),room,16);
    memcpy(message+sizeof(cap_label)+16,id,16);auth_hmac(key,32,message,sizeof(message),capability);
    memcpy(identity,id_label,sizeof(id_label));memcpy(identity+sizeof(id_label),id,16);
    auth_sha256(identity,sizeof(identity),player);auth_erase(message,sizeof(message));auth_erase(identity,sizeof(identity));
}
static int account_view_begin(AccountView *v,const unsigned char session[16],const unsigned char room[16],const char *account)
{
    unsigned any_session=0,any_room=0;
    for(unsigned i=0;i<16;i++) { any_session|=session[i];any_room|=room[i]; }
    if(!any_session || !any_room || !account_hash_valid(account) || v->generation==UINT64_MAX)return 0;
    uint64_t next=v->generation+1;memset(v,0,sizeof(*v));v->generation=next;v->active=1;
    memcpy(v->session,session,16);memcpy(v->room,room,16);memcpy(v->account,account,ACCOUNT_HASH_BYTES);return 1;
}
static void account_view_leave(AccountView *v)
{ v->active=0;v->ready=0;v->updated=0;memset(&v->snapshot,0,sizeof(v->snapshot)); }
static int account_view_offer(AccountView *v,uint64_t generation,const unsigned char session[16],const AccountSnapshot *s,uint64_t now)
{
    if(!v->active || generation!=v->generation || !auth_equal(session,v->session,16) ||
       !account_snapshot_valid(s) || strcmp(s->account,v->account) ||
       (v->ready && (now<v->updated || s->revision<v->snapshot.revision)))return 0;
    /* A repeated revision may refresh host-approved name/level policy, but
     * cannot secretly change the ledger's credits or XP. */
    if(v->ready && s->revision==v->snapshot.revision &&
       (s->credits!=v->snapshot.credits || s->xp!=v->snapshot.xp))return 0;
    v->snapshot=*s;v->updated=now;v->ready=1;return 1;
}
static AccountViewTicket account_view_ticket(const AccountView *v)
{
    AccountViewTicket t={.generation=v->generation,.revision=v->snapshot.revision};
    memcpy(t.session,v->session,16);return t;
}
static int account_view_current(const AccountView *v,const AccountViewTicket *t,uint64_t now)
{
    return v->active && v->ready && v->generation==t->generation &&
        auth_equal(v->session,t->session,16) && v->snapshot.revision==t->revision &&
        account_hash_valid(v->account) && account_snapshot_valid(&v->snapshot) &&
        !strcmp(v->account,v->snapshot.account) &&
        now>=v->updated && now-v->updated<=ACCOUNT_VIEW_TTL;
}
