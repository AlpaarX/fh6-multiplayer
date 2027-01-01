#pragma once
/* Value-only authenticated purchase messages. No client price or native pointer
 * enters a buy request; the ledger decides both cost and ownership. */
#include "accounts/account_view.h"
#include "session/auth_wire.h"
enum { PURCHASE_QUOTE_REQUEST=28,PURCHASE_QUOTE_REPLY=100,
       PURCHASE_BUY_REQUEST=44,PURCHASE_BUY_PAINT_REQUEST=52,PURCHASE_BUY_MAX_REQUEST=52,
       PURCHASE_BUY_REPLY=76,PURCHASE_QUOTE_TTL=2000 };
typedef struct { uint32_t kind,index; } PurchasePaint;
static int purchase_paint_valid(const PurchasePaint *paint)
{ return paint && paint->kind<=1 && paint->index<=65535 && (paint->kind || !paint->index); }
typedef struct {
    AccountViewTicket ticket;
    unsigned pending,ready,status;
    uint32_t model,price;
    uint64_t catalog_version,revision,deadline;
    unsigned char nonce[16],server[32];
} PurchaseQuote;
typedef struct {
    unsigned active,received,status;
    unsigned char request[PURCHASE_BUY_MAX_REQUEST],instance[16];
    uint32_t request_bytes;
    uint64_t committed_revision;
    uint32_t credits;
} PurchaseIntent;
static int purchase_status_valid(unsigned status)
{ return status==0 || status==400 || status==403 || status==409 || status==503; }
static int purchase_quote_current(const PurchaseQuote *q,const AccountView *account,uint64_t now)
{
    return q->ready && !q->status && q->model && q->price && q->price<=999999999 &&
        q->catalog_version && q->catalog_version<=INT64_MAX && q->revision<INT64_MAX &&
        auth_nonzero(q->server,32) && now<q->deadline && q->revision==account->snapshot.revision &&
        account_view_current(account,&q->ticket,now);
}
static int purchase_quote_request(PurchaseQuote *q,const AccountView *account,uint32_t model,
                                  const unsigned char nonce[16],unsigned char out[PURCHASE_QUOTE_REQUEST])
{
    if(!account->active || !model || !auth_nonzero(nonce,16))return 0;
    AccountViewTicket ticket=account_view_ticket(account);
    /* A background renewal must not erase a still-current displayed quote.
     * Its old deadline remains in force until the new reply is validated. */
    int same=q->model==model && q->ticket.generation==ticket.generation &&
        q->ticket.revision==ticket.revision && auth_equal(q->ticket.session,ticket.session,16);
    if(!same)*q=(PurchaseQuote){.ticket=ticket,.model=model};
    q->pending=1;
    memcpy(q->nonce,nonce,16);memcpy(out,"FH6PCQ01",8);memcpy(out+8,nonce,16);auth_put32(out+24,model);return 1;
}
static int purchase_quote_receive(PurchaseQuote *q,const AccountView *account,const void *input,unsigned bytes,uint64_t now)
{
    const unsigned char *p=input;
    if(!q->pending || !account->active || account->generation!=q->ticket.generation ||
       !auth_equal(account->session,q->ticket.session,16) || bytes!=PURCHASE_QUOTE_REPLY ||
       memcmp(p,"FH6PCV01",8) || !auth_equal(p+8,account->session,16) ||
       !auth_equal(p+24,q->nonce,16) || auth_u32(p+44)!=q->model || now>UINT64_MAX-PURCHASE_QUOTE_TTL)return 0;
    unsigned status=auth_u32(p+40);uint32_t price=auth_u32(p+48);
    uint64_t version=auth_u64(p+52),revision=auth_u64(p+60);
    if(!purchase_status_valid(status) || (status!=503 && !auth_nonzero(p+68,32)))return 0;
    if(!status) {
        if(!price || price>999999999 || !version || version>INT64_MAX || revision>=INT64_MAX)return 0;
    } else if(price || version || revision)return 0;
    q->pending=0;q->ready=!status;q->status=status;q->price=price;
    q->catalog_version=version;q->revision=revision;q->deadline=now+PURCHASE_QUOTE_TTL;memcpy(q->server,p+68,32);
    /* Keep the quoted account revision, so a concurrent refresh cannot make an
     * old price consent authorize a new purchase after unrelated spending. */
    q->ticket.revision=revision;return 1;
}
static int purchase_intent_load_bytes(PurchaseIntent *i,const unsigned char *raw,unsigned bytes)
{
    int painted=bytes==PURCHASE_BUY_PAINT_REQUEST;
    if((bytes!=PURCHASE_BUY_REQUEST && !painted) || memcmp(raw,painted ? "FH6PBQ02":"FH6PBQ01",8) || !auth_nonzero(raw+8,16) || auth_u64(raw+24)>=INT64_MAX ||
       !auth_u64(raw+32) || auth_u64(raw+32)>INT64_MAX || !auth_u32(raw+40))return 0;
    if(painted) { PurchasePaint paint={auth_u32(raw+44),auth_u32(raw+48)};if(!purchase_paint_valid(&paint))return 0; }
    *i=(PurchaseIntent){.active=1,.request_bytes=bytes};memcpy(i->request,raw,bytes);return 1;
}
static int purchase_intent_load(PurchaseIntent *i,const unsigned char raw[PURCHASE_BUY_REQUEST])
{ return purchase_intent_load_bytes(i,raw,PURCHASE_BUY_REQUEST); }
static PurchasePaint purchase_intent_paint(const PurchaseIntent *i)
{
    PurchasePaint paint={0};
    if(i->request_bytes==PURCHASE_BUY_PAINT_REQUEST) { paint.kind=auth_u32(i->request+44);paint.index=auth_u32(i->request+48); }
    return paint;
}
static int purchase_intent_begin(PurchaseIntent *i,const PurchaseQuote *q,const AccountView *account,
                                 const unsigned char request_id[16],uint64_t now)
{
    if(i->active || !purchase_quote_current(q,account,now) ||
       account->snapshot.credits<q->price || !auth_nonzero(request_id,16))return 0;
    unsigned char request[PURCHASE_BUY_REQUEST];memcpy(request,"FH6PBQ01",8);memcpy(request+8,request_id,16);
    auth_put64(request+24,q->revision);auth_put64(request+32,q->catalog_version);auth_put32(request+40,q->model);
    return purchase_intent_load(i,request);
}
static int purchase_intent_begin_paint(PurchaseIntent *i,const PurchaseQuote *q,const AccountView *account,
                                       const unsigned char request_id[16],uint64_t now,const PurchasePaint *paint)
{
    if(!purchase_paint_valid(paint) || i->active || !purchase_quote_current(q,account,now) ||
       account->snapshot.credits<q->price || !auth_nonzero(request_id,16))return 0;
    unsigned char request[PURCHASE_BUY_PAINT_REQUEST];memcpy(request,"FH6PBQ02",8);memcpy(request+8,request_id,16);
    auth_put64(request+24,q->revision);auth_put64(request+32,q->catalog_version);auth_put32(request+40,q->model);
    auth_put32(request+44,paint->kind);auth_put32(request+48,paint->index);
    return purchase_intent_load_bytes(i,request,sizeof(request));
}
static int purchase_intent_receive(PurchaseIntent *i,const unsigned char session[16],const void *input,unsigned bytes)
{
    const unsigned char *p=input;
    if(!i->active || i->received || !auth_nonzero(session,16) || bytes!=PURCHASE_BUY_REPLY ||
       memcmp(p,"FH6PBV01",8) || !auth_equal(p+8,session,16) ||
       !auth_equal(p+24,i->request+8,16) || auth_u32(p+44)!=auth_u32(i->request+40))return 0;
    unsigned status=auth_u32(p+40);uint64_t revision=auth_u64(p+64);uint32_t credits=auth_u32(p+72);
    if(!purchase_status_valid(status))return 0;
    if(!status) {
        if(!auth_nonzero(p+48,16) || revision!=auth_u64(i->request+24)+1 || credits>999999999)return 0;
    } else if(auth_nonzero(p+48,16) || revision || credits)return 0;
    i->status=status;i->committed_revision=revision;i->credits=credits;memcpy(i->instance,p+48,16);
    /* An unavailable reply is uncertain: retain exact intent for retry. */
    i->received=status!=503;return 1;
}
