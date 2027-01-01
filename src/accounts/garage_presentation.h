#pragma once
/* Value-only, versioned UI input. Server instance IDs never become native
 * pointers or native garage IDs. Driving still uses car-use authorization. */
#include "accounts/account_view.h"
#include "accounts/garage_wire.h"
typedef struct {
    uint32_t ready,count;
    uint64_t generation,revision,deadline;
    unsigned char session[16],room[16];
    char account[ACCOUNT_HASH_BYTES];
    GarageEntry cars[GARAGE_LIMIT];
} GaragePresentation;
static int garage_presentation_rows_valid(const GaragePresentation *p)
{
    if(p->count>GARAGE_LIMIT)return 0;
    for(unsigned i=0;i<p->count;i++)
        if(!p->cars[i].model || !auth_nonzero(p->cars[i].id,16) ||
           p->cars[i].paint_kind>1 || p->cars[i].paint_index>65535 ||
           (!p->cars[i].paint_kind && p->cars[i].paint_index) ||
           (i && memcmp(p->cars[i-1].id,p->cars[i].id,16)>=0))return 0;
    return 1;
}
static int garage_presentation_current(const GaragePresentation *p,const AccountView *account,uint64_t now)
{
    AccountViewTicket ticket=account_view_ticket(account);
    return p->ready==1 && now<p->deadline && account_view_current(account,&ticket,now) &&
        p->generation==account->generation && p->revision==account->snapshot.revision &&
        auth_equal(p->session,account->session,16) && auth_equal(p->room,account->room,16) &&
        !memcmp(p->account,account->account,ACCOUNT_HASH_BYTES) && garage_presentation_rows_valid(p);
}
static int garage_presentation_set(GaragePresentation *p,const GarageView *g,const AccountView *account,uint64_t now)
{
    memset(p,0,sizeof(*p));AccountViewTicket ticket=account_view_ticket(account);
    if(!account_view_current(account,&ticket,now) || account->updated>UINT64_MAX-ACCOUNT_VIEW_TTL ||
       !garage_view_current(g,account->session,now) || g->count>GARAGE_LIMIT ||
       g->revision!=account->snapshot.revision)return 0;
    p->ready=1;p->count=g->count;p->generation=account->generation;p->revision=g->revision;
    uint64_t deadline=account->updated+ACCOUNT_VIEW_TTL;
    p->deadline=g->deadline<deadline ? g->deadline:deadline;
    memcpy(p->session,account->session,16);memcpy(p->room,account->room,16);
    memcpy(p->account,account->account,sizeof(p->account));
    if(p->count)memcpy(p->cars,g->cars,p->count*sizeof(*p->cars));
    if(!garage_presentation_current(p,account,now)) { memset(p,0,sizeof(*p));return 0; }
    return 1;
}
