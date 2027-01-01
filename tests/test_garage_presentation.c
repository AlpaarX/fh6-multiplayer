#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "accounts/garage_presentation.h"
static void fixture(AccountView *a,GarageView *g)
{
    unsigned char sid[16]={1},room[16]={2};char account[65];memset(account,'a',64);account[64]=0;
    memset(a,0,sizeof(*a));assert(account_view_begin(a,sid,room,account));
    AccountSnapshot s={.revision=2,.schema=1,.credits=98456,.xp=2200,.level=3,.xp_per_level=1000};
    memcpy(s.account,account,sizeof(account));strcpy(s.name,"Server Preview");
    assert(account_view_offer(a,a->generation,sid,&s,100));
    garage_view_begin(g,sid);g->revision=2;g->valid=1;g->deadline=2000;g->count=1;
    g->cars[0].id[15]=1;g->cars[0].model=3176;
}
int main(void)
{
    AccountView a;GarageView *g=calloc(1,sizeof(*g));GaragePresentation *p=calloc(1,sizeof(*p));assert(g && p);
    fixture(&a,g);assert(garage_presentation_set(p,g,&a,100));
    assert(p->count==1 && p->cars[0].model==3176 && p->revision==2 && p->deadline==2000);
    assert(garage_presentation_current(p,&a,1999));assert(!garage_presentation_current(p,&a,2000));
    a.generation++;assert(!garage_presentation_current(p,&a,100));a.generation--;
    p->session[0]++;assert(!garage_presentation_current(p,&a,100));p->session[0]--;
    p->room[0]++;assert(!garage_presentation_current(p,&a,100));p->room[0]--;
    p->account[0]='b';assert(!garage_presentation_current(p,&a,100));p->account[0]='a';
    p->revision++;assert(!garage_presentation_current(p,&a,100));
    fixture(&a,g);g->revision=3;assert(!garage_presentation_set(p,g,&a,100) && !p->ready && !p->count);
    fixture(&a,g);g->session[0]++;assert(!garage_presentation_set(p,g,&a,100));
    fixture(&a,g);g->valid=0;g->working=1;assert(!garage_presentation_set(p,g,&a,100));
    fixture(&a,g);assert(!garage_presentation_set(p,g,&a,2101));
    fixture(&a,g);g->cars[0].model=0;assert(!garage_presentation_set(p,g,&a,100) && !p->ready);
    fixture(&a,g);g->count=4097;assert(!garage_presentation_set(p,g,&a,100));
    fixture(&a,g);g->count=2;g->cars[1]=g->cars[0];assert(!garage_presentation_set(p,g,&a,100));
    fixture(&a,g);g->count=0;assert(garage_presentation_set(p,g,&a,100) && p->ready && !p->count);
    account_view_leave(&a);assert(!garage_presentation_current(p,&a,100));
    free(g);free(p);puts("garage presentation: complete coherent revision, account/session/generation binding, expiry, malformed rows and leave PASS");
    return 0;
}
