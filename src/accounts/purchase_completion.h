#pragma once
#include "accounts/purchase_back.h"
/* Consume a successful server receipt once and leave the exact paint page via
 * native UI navigation. No stock purchase/paint/save callback is invoked. */
static struct {
    void *page;
    PurchaseQuote consent;
    PurchasePaint paint;
    uint64_t submit;
    unsigned char previous_request[16],request[16];
    unsigned bound,close_issued;
    unsigned request_bytes;
} purchase_completion;
static int completion_waiting(void *page)
{ return purchase_completion.page==page; }
static void completion_clear(void)
{
    void *page=purchase_completion.page;
    memset(&purchase_completion,0,sizeof(purchase_completion));
    if(page)native_release(page);
}
static int completion_guard(void)
{ return purchase_back_guard(); }
/* Called on explicit confirmation while holding the producer mutex. Save the
 * previous receipt ID so an older COMMITTED phase cannot consume a new click. */
static int completion_begin_paint(void *page,const PurchaseQuote *quote,uint64_t submit,const PurchasePaint *paint,unsigned painted)
{
    if(purchase_completion.page || !page || !quote || !submit || !purchase_paint_valid(paint) || (!painted && paint->kind))return 0;
    purchase_completion.page=page;native_retain(page);
    purchase_completion.consent=*quote;purchase_completion.submit=submit;
    purchase_completion.paint=*paint;purchase_completion.request_bytes=painted ? PURCHASE_BUY_PAINT_REQUEST:PURCHASE_BUY_REQUEST;
    if(input->intent.active)memcpy(purchase_completion.previous_request,input->intent.request+8,16);
    return 1;
}
static inline int completion_begin(void *page,const PurchaseQuote *quote,uint64_t submit)
{ PurchasePaint paint={0};return completion_begin_paint(page,quote,submit,&paint,0); }
static int completion_receipt_matches(void)
{
    const PurchaseIntent *intent=&input->intent;
    const PurchaseQuote *consent=&purchase_completion.consent;
    if(!intent->active || intent->request_bytes!=purchase_completion.request_bytes ||
       memcmp(intent->request,intent->request_bytes==PURCHASE_BUY_PAINT_REQUEST ? "FH6PBQ02":"FH6PBQ01",8) ||
       !auth_nonzero(intent->request+8,16) ||
       auth_equal(intent->request+8,purchase_completion.previous_request,16) ||
       auth_u32(intent->request+40)!=consent->model ||
       auth_u64(intent->request+24)!=consent->revision ||
       auth_u64(intent->request+32)!=consent->catalog_version)return 0;
    PurchasePaint paint=purchase_intent_paint(intent);
    if(paint.kind!=purchase_completion.paint.kind || paint.index!=purchase_completion.paint.index)return 0;
    if(purchase_completion.bound)return auth_equal(intent->request+8,purchase_completion.request,16);
    memcpy(purchase_completion.request,intent->request+8,16);purchase_completion.bound=1;return 1;
}
/* Runs in the existing serialized owner callback after native_page(). A quote's
 * old revision is deliberately NOT revalidated: committing changes revision.
 * COMMITTED is published only after durable receipt + coherent exact inventory. */
static unsigned completion_tick(int live,void *registered_page)
{
    void *page=purchase_completion.page;if(!page)return 0;
    if(!live || input->account.generation!=purchase_completion.consent.ticket.generation ||
       !auth_equal(input->account.session,purchase_completion.consent.ticket.session,16)) {
        completion_clear();return 0;
    }
    if(!*((unsigned char *)page+0x3E1) && lookup_complete && lookup_registered!=page) {
        completion_clear();return 0;
    }
    if(purchase_completion.close_issued)return 8;
    if(input->native.submit!=purchase_completion.submit ||
       input->acknowledged_submit!=purchase_completion.submit)return 0;
    /* A host refusal can occur before a new intent exists. Its explicit ACK
     * distinguishes this click from an older receipt/refusal still in IPC. */
    if(input->phase==PURCHASE_REFUSED && input->error) {
        completion_clear();return 0;
    }
    if(!completion_receipt_matches())return 0;
    const PurchaseIntent *intent=&input->intent;
    AccountViewTicket ticket=account_view_ticket(&input->account);
    if(input->phase!=PURCHASE_COMMITTED || input->error || !intent->received || intent->status ||
       !auth_nonzero(intent->instance,16) || !account_view_current(&input->account,&ticket,GetTickCount64()) ||
       input->account.snapshot.revision<intent->committed_revision ||
       intent->committed_revision!=purchase_completion.consent.revision+1 ||
       !auth_equal(input->quote.server,purchase_completion.consent.server,32) ||
       registered_page!=page || *(uintptr_t *)page!=image+0x7031328 ||
       !*((unsigned char *)page+0x3E1) ||
       *(uint32_t *)((char *)page+0x50C)!=purchase_completion.consent.model)return 0;
    /* Notify the native workflow through its normal Back event.
     * Set the latch before calling: navigation may synchronously detach page. */
    purchase_completion.close_issued=1;
    if(!purchase_back_request(page))blocked(509);
    return 8;
}
