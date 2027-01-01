#pragma once
/* UI-context-only presentation adapter. Transport data supplies values, never
 * native pointers. Every retained receiver comes from the original getter. */
#include "accounts/account_view.h"
typedef void **(*AccountGetter)(void **,void *,void *);
typedef struct {
    void (*retain)(void *);void (*release)(void *);
    void **(*box)(void **,const uint32_t *);
    void **(*string)(void **,const char *);
    void (*notify)(void *,void *);
    int (*context)(void);
    int (*is_bar)(void *);
    AccountGetter credits,user,name;
    void *credits_property,*user_property,*name_property;
    AccountGetter xp;void **(*box_xp)(void **,const uint32_t *);void *xp_property;
} AccountPropertyAPI;
typedef struct {
    AccountPropertyAPI api;AccountView view;
    void *bar,*profile;
    unsigned enabled;
} AccountProperties;
static void account_properties_clear(AccountProperties *p)
{
    void *bar=p->bar,*profile=p->profile;p->bar=p->profile=NULL;
    if(profile)p->api.release(profile);
    if(bar)p->api.release(bar);
}
static void **account_properties_user(AccountProperties *p,void **out,void *property,void *receiver)
{
    void **result=p->api.user(out,property,receiver);
    if(!p->enabled || !p->api.context() || !receiver || !p->api.is_bar(receiver))return result;
    if(p->bar!=receiver || p->profile!=*out) {
        p->api.retain(receiver);if(*out)p->api.retain(*out);
        account_properties_clear(p);p->bar=receiver;p->profile=*out;
    }
    return result;
}
static int account_properties_current(AccountProperties *p,uint64_t now)
{
    AccountViewTicket t=account_view_ticket(&p->view);
    return p->enabled && p->api.context() && account_view_current(&p->view,&t,now);
}
static void **account_properties_credits(AccountProperties *p,void **out,void *property,void *receiver,uint64_t now)
{
    if(p->enabled && p->view.active && p->api.context() && receiver && p->api.is_bar(receiver)) {
        uint32_t value=account_properties_current(p,now) ? p->view.snapshot.credits:0;
        return p->api.box(out,&value);
    }
    return p->api.credits(out,property,receiver);
}
static void **account_properties_name(AccountProperties *p,void **out,void *property,void *receiver,uint64_t now)
{
    if(p->enabled && p->view.active && p->api.context() && receiver && receiver==p->profile)
        return p->api.string(out,account_properties_current(p,now) ? p->view.snapshot.name:"Server unavailable");
    return p->api.name(out,property,receiver);
}
static void **account_properties_xp(AccountProperties *p,void **out,void *property,void *receiver,uint64_t now)
{
    if(p->enabled && p->view.active && p->api.context() && receiver && receiver==p->profile) {
        uint32_t value=account_properties_current(p,now) ? p->view.snapshot.xp:0;
        return p->api.box_xp(out,&value);
    }
    return p->api.xp(out,property,receiver);
}
/* Called by retained UI work after checking producer/session freshness. It
 * changes presentation only; neither receiver's persistent fields are written. */
static int account_properties_apply(AccountProperties *p,const AccountView *view,uint64_t now)
{
    if(!p->api.context())return 0;
    AccountViewTicket t=account_view_ticket(view);
    p->view=*view;
    if(!account_view_current(view,&t,now))p->view.ready=0;
    if(p->bar)p->api.notify(p->bar,p->api.credits_property);
    if(p->profile)p->api.notify(p->profile,p->api.name_property);
    if(p->profile && p->api.xp_property)p->api.notify(p->profile,p->api.xp_property);
    if(!p->view.active)account_properties_clear(p);
    return 1;
}
static int account_properties_disable(AccountProperties *p)
{
    if(!p->api.context())return 0;
    p->enabled=0;account_view_leave(&p->view);
    if(p->bar)p->api.notify(p->bar,p->api.credits_property);
    if(p->profile)p->api.notify(p->profile,p->api.name_property);
    if(p->profile && p->api.xp_property)p->api.notify(p->profile,p->api.xp_property);
    account_properties_clear(p);return 1;
}
