#include <assert.h>
#include <stdio.h>
#include "accounts/account_properties.h"
typedef struct { unsigned refs,value; } Object;
static Object bar={1,11},profile={1,22},other={1,33},boxed={0},named={0};
static unsigned notifications,context_ok=1;static char text[193];
static void retain(void *v) { ((Object *)v)->refs++; }
static void release(void *v) { assert(((Object *)v)->refs);((Object *)v)->refs--; }
static int context(void) { return context_ok; }
static int is_bar(void *v) { return v==&bar; }
static void notify(void *v,void *property) { assert(v && property);notifications++; }
static void **box(void **out,const uint32_t *v) { boxed.value=*v;retain(&boxed);*out=&boxed;return out; }
static void **string(void **out,const char *v) { strcpy(text,v);retain(&named);*out=&named;return out; }
static void **original_credits(void **out,void *property,void *receiver)
{ (void)property;(void)receiver;uint32_t value=11;return box(out,&value); }
static void **original_name(void **out,void *property,void *receiver)
{ (void)property;(void)receiver;return string(out,"Xbox Name"); }
static void **original_user(void **out,void *property,void *receiver)
{ (void)property;*out=receiver==&bar ? &profile:&other;retain(*out);return out; }
int main(void)
{
    AccountProperties p={.enabled=1,.api={.retain=retain,.release=release,.box=box,.string=string,
        .notify=notify,.context=context,.is_bar=is_bar,.credits=original_credits,.name=original_name,
        .user=original_user,.credits_property=(void *)1,.name_property=(void *)2}};
    unsigned char session[16]={1},room[16]={2};AccountView view={0};
    AccountSnapshot s={.schema=1,.revision=1,.credits=450,.xp=2000,.level=3,.xp_per_level=1000,.name="Server Racer"};
    memset(s.account,'a',64);assert(account_view_begin(&view,session,room,s.account));
    assert(account_view_offer(&view,view.generation,session,&s,100));
    assert(account_properties_apply(&p,&view,100));
    void *out=NULL;account_properties_user(&p,&out,NULL,&bar);release(out);
    assert(bar.refs==2 && profile.refs==2);
    account_properties_user(&p,&out,NULL,&bar);release(out);assert(bar.refs==2 && profile.refs==2);
    account_properties_credits(&p,&out,NULL,&bar,101);assert(boxed.value==450);release(out);
    account_properties_name(&p,&out,NULL,&profile,101);assert(!strcmp(text,"Server Racer"));release(out);
    account_properties_name(&p,&out,NULL,&other,101);assert(!strcmp(text,"Xbox Name"));release(out);
    context_ok=0;assert(!account_properties_apply(&p,&view,102));
    account_properties_credits(&p,&out,NULL,&bar,102);assert(boxed.value==11);release(out);context_ok=1;
    /* No stale server amount is ever applied. */
    account_properties_credits(&p,&out,NULL,&bar,2101);assert(boxed.value==0);release(out);
    account_properties_name(&p,&out,NULL,&profile,2101);assert(!strcmp(text,"Server unavailable"));release(out);
    account_view_leave(&view);assert(account_properties_apply(&p,&view,2101));
    assert(bar.refs==1 && profile.refs==1 && notifications==2);
    assert(account_properties_disable(&p));
    assert(!boxed.refs && !named.refs && bar.value==11 && profile.value==22);
    puts("account properties: native layout preserved, scoped display, UI context, stale refusal and balanced ownership PASS");
    return 0;
}
