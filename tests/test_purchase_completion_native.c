/* Real owner completion state and Back event wrapper. Isolated fixture page,
 * sparse event metadata and native Back callee only; no game discovery/input. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "native/process_support.h"
#include "accounts/purchase_shared.h"
#define check(x) do { if(!(x)) { printf("purchase completion fixture failed at %u\n",(unsigned)__LINE__);fflush(NULL);ExitProcess(2); } } while(0)
static uintptr_t image=UINT64_C(0x140000000);
static PurchaseShared storage,*input=&storage;
static unsigned char page[0x520],other_page[0x520];
static int lookup_complete=1;static void *lookup_registered=page;
static unsigned owner=1,guard_enabled=1,back_calls,back_result=1,detach_on_back,blocked_code;
static int native_context(void) { return owner; }
static void native_retain(void *p) { check(p==page);++*(uint32_t *)((char *)p+8); }
static void native_release(void *p) { check(p==page && *(uint32_t *)(page+8)>1);--*(uint32_t *)(page+8); }
static void blocked(unsigned error) { blocked_code=error; }
static unsigned char native_back(void *p)
{
    check(p==page);++back_calls;
    if(detach_on_back) { page[0x3E1]=0;lookup_registered=NULL; }
    return (unsigned char)back_result;
}
static uintptr_t back_address(unsigned rva)
{ check(rva==0x4E715A0);return (uintptr_t)native_back; }
#define PURCHASE_BACK_GUARD() guard_enabled
#define PURCHASE_BACK_ADDRESS(rva) back_address(rva)
#include "accounts/purchase_completion.h"
static PurchaseQuote consent;
static unsigned serial=10;
static void pending_intent(unsigned id)
{
    PurchaseIntent *i=&input->intent;memset(i,0,sizeof(*i));i->active=1;i->request_bytes=PURCHASE_BUY_REQUEST;
    memcpy(i->request,"FH6PBQ01",8);i->request[8]=(unsigned char)id;
    auth_put64(i->request+24,consent.revision);auth_put64(i->request+32,consent.catalog_version);auth_put32(i->request+40,consent.model);
}
static void reset(void)
{
    completion_clear();check(*(uint32_t *)(page+8)==1);
    memset(input,0,sizeof(*input));input->account=(AccountView){.active=1,.ready=1,.generation=1,.updated=GetTickCount64()};
    AccountView *a=&input->account;a->session[0]=1;a->room[0]=2;memset(a->account,'b',64);
    a->snapshot=(AccountSnapshot){.schema=1,.revision=11,.credits=48456,.level=1,.xp_per_level=1000};
    memcpy(a->snapshot.account,a->account,65);strcpy(a->snapshot.name,"Server");
    consent=(PurchaseQuote){.ticket=account_view_ticket(a),.model=342,.price=25000,.revision=11,.catalog_version=4};consent.server[0]=9;
    input->quote=consent;input->native.submit=++serial;input->acknowledged_submit=serial;
    page[0x3E1]=1;*(uint32_t *)(page+0x50C)=342;lookup_complete=1;lookup_registered=page;
    owner=guard_enabled=back_result=1;blocked_code=detach_on_back=0;
}
static void begin(void)
{ check(completion_begin(page,&consent,serial));check(completion_waiting(page) && *(uint32_t *)(page+8)==2); }
static void receipt(void)
{
    input->phase=PURCHASE_COMMITTED;input->error=0;input->intent.received=1;input->intent.status=0;
    input->intent.instance[0]=7;input->intent.committed_revision=12;input->account.snapshot.revision=12;
}
static void clear_check(void)
{ completion_clear();check(!completion_waiting(page) && *(uint32_t *)(page+8)==1); }
void entry(void)
{
    *(uintptr_t *)page=image+0x7031328;*(uint32_t *)(page+8)=1;
    check(VirtualAlloc((void *)(image+0xAB20000),0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)==(void *)(image+0xAB20000));
    *(uintptr_t *)(image+0xAB24920)=image+0x706DD90;unsigned char *name=(void *)(image+0xAB24930);
    memcpy(name,"back",5);*(uint64_t *)(name+16)=4;*(uint64_t *)(name+24)=15;
    reset();pending_intent(1);receipt();begin();unsigned before=back_calls;
    /* An old receipt can never satisfy another explicit click. */
    check(!completion_tick(1,page) && back_calls==before && completion_waiting(page));
    pending_intent(2);input->phase=PURCHASE_PENDING;input->intent.status=503;
    check(!completion_tick(1,page) && completion_waiting(page) && back_calls==before);
    receipt();input->acknowledged_submit--;
    check(!completion_tick(1,page) && completion_waiting(page));input->acknowledged_submit=serial;
    check(completion_tick(1,page)==8 && back_calls==before+1 && purchase_completion.close_issued);
    check(completion_tick(1,page)==8 && back_calls==before+1); /* Once while detach is deferred. */
    page[0x3E1]=0;lookup_registered=NULL;check(!completion_tick(1,NULL) && *(uint32_t *)(page+8)==1);
    /* Host refusal may happen without any newly created intent. Only the ACK
     * for this exact submit releases the page and permits another click. */
    reset();pending_intent(1);begin();input->phase=PURCHASE_REFUSED;input->error=409;input->acknowledged_submit--;
    check(!completion_tick(1,page) && completion_waiting(page));input->acknowledged_submit=serial;
    check(!completion_tick(1,page) && !completion_waiting(page) && *(uint32_t *)(page+8)==1);
    /* Wrong identity/schema/receipt fields never cause native navigation. */
    for(unsigned scenario=0;scenario<10;scenario++) {
        reset();begin();pending_intent(2);receipt();before=back_calls;
        switch(scenario) {
        case 0:auth_put32(input->intent.request+40,3176);break;
        case 1:auth_put64(input->intent.request+24,10);break;
        case 2:auth_put64(input->intent.request+32,3);break;
        case 3:input->quote.server[0]=10;break;
        case 4:memset(input->intent.instance,0,16);break;
        case 5:input->intent.committed_revision=13;break;
        case 6:input->account.snapshot.revision=11;break;
        case 7:*(uint32_t *)(page+0x50C)=3176;break;
        case 8:input->intent.request[0]='X';break;
        case 9:input->native.submit--;break;
        }
        check(!completion_tick(1,page) && back_calls==before && completion_waiting(page));clear_check();
    }
    reset();begin();pending_intent(2);input->phase=PURCHASE_PENDING;
    check(!completion_tick(1,page) && purchase_completion.bound);receipt();input->intent.request[8]=3;
    check(!completion_tick(1,page));input->intent.request[8]=2;
    check(completion_tick(1,page)==8);clear_check();
    /* A different native page, failed/unavailable receipt, or expired account
     * cannot complete the retained page even when model and IDs look valid. */
    reset();begin();pending_intent(2);receipt();check(!completion_tick(1,other_page));
    input->phase=PURCHASE_UNAVAILABLE;input->error=503;check(!completion_tick(1,page) && completion_waiting(page));clear_check();
    for(unsigned scenario=0;scenario<4;scenario++) {
        reset();begin();pending_intent(2);receipt();before=back_calls;
        if(!scenario)input->account.generation++;else if(scenario==1)input->account.session[0]++;
        else if(scenario==2) { page[0x3E1]=0;lookup_registered=NULL; }
        check(!completion_tick(scenario!=3,page) && !completion_waiting(page) && back_calls==before && *(uint32_t *)(page+8)==1);
    }
    reset();begin();pending_intent(2);receipt();input->account.updated=0;before=back_calls;
    check(!completion_tick(1,page) && back_calls==before);clear_check();
    /* Exercise the real Back wrapper guards and event metadata, not a mock
     * completion function that could accidentally hide manager-close usage. */
    reset();begin();pending_intent(2);receipt();name[0]='X';before=back_calls;
    check(completion_tick(1,page)==8 && blocked_code==509 && back_calls==before);
    name[0]='b';clear_check();
    reset();begin();pending_intent(2);receipt();guard_enabled=0;before=back_calls;
    check(completion_tick(1,page)==8 && blocked_code==509 && back_calls==before);clear_check();
    reset();begin();pending_intent(2);receipt();detach_on_back=1;before=back_calls;
    check(completion_tick(1,page)==8 && back_calls==before+1);check(!completion_tick(1,NULL) && *(uint32_t *)(page+8)==1);
    puts("purchase completion: exact new receipt and ACK, refusal unlock, uncertain retry, Back-only once and retained-page cleanup PASS");fflush(NULL);ExitProcess(0);
}
