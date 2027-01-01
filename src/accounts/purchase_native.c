/* Experimental native server purchase routing. Transient UI only; no native
 * save purchase or ownership mutation is invoked. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include "native/process_support.h"
#include "accounts/purchase_shared.h"
#include "accounts/account_bar_locator.h"
#include "accounts/purchase_native_contract.h"
static uintptr_t image;
static HANDLE mapping,mutex;
static PurchaseShared *shared,*input;
static volatile LONG running,pending,retired;
typedef unsigned char (*InputAction)(void *,void *);
typedef void (*ConfirmAction)(void *);
static const uintptr_t input_tables[]={0x703C3F0,0x703C460};
static uintptr_t input_shadows[2][7];
static unsigned hooked;
static void *price_page,*consent_page;
static uint32_t original_price,original_tag_price,projected_price;
static PurchaseQuote consent_quote;
static PurchasePaint consent_paint;
static uint64_t submit_serial;
static int lookup_complete;
static void *lookup_registered;
static void native_retain(void *p) { if(p)++*(uint32_t *)((char *)p+8); }
static void native_release(void *p)
{ if(p && !--*(uint32_t *)((char *)p+8))((void (*)(void *))(image+0x441840))(p); }
static void native_notify(void *receiver,void *property)
{
    unsigned char args[0x28]={0};
    ((void *(*)(void *))(image+0x3C4E260))(args);
    *(uintptr_t *)args=image+0x63F8D38;memcpy(args+0x20,&property,8);native_retain(property);
    ((void (*)(void *,void *,void *,void *))(image+0x3B9D7B0))(receiver,property,receiver,args);
    native_release(property);((void (*)(void *))(image+0x3C4F490))(args);
}
static int native_context(void)
{
    DWORD owner=0;SIZE_T got=0;
    if(!ReadProcessMemory(GetCurrentProcess(),(void *)(image+0xA96EEAC),&owner,4,&got) || got!=4 || owner!=GetCurrentThreadId())return 0;
    return ((unsigned char (*)(void))(image+0x3D3CFE0))() &&
        ((void *(*)(unsigned))(image+0x3C60150))(1)==((void *(*)(void))(image+0x3D354D0))();
}
static int native_word(void *context,uintptr_t at,uint64_t *out)
{ (void)context;SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),(void *)at,out,8,&got) && got==8; }
static void *native_page(void)
{
    lookup_complete=0;lookup_registered=NULL;
    AccountBarSearch *search=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*search));
    if(!search)return NULL;
    search->base=image;search->garage=1;search->page_type=0x7031328;search->read=native_word;
    void *page=account_bar_locate(search) ? (void *)search->bar:NULL;
    lookup_complete=!search->failed;lookup_registered=page;
    HeapFree(GetProcessHeap(),0,search);
    return page && *((unsigned char *)page+0x3E1) ? page:NULL;
}
static int guard(void)
{
    WCHAR path[2048];BYTE digest[32];image=(uintptr_t)GetModuleHandleW(NULL);
    if(!GetModuleFileNameW(NULL,path,2048) || !hash_file(path,digest) || memcmp(digest,expected_digest,32))return 0;
    IMAGE_DOS_HEADER *dos=(void *)image;IMAGE_NT_HEADERS64 *nt=(void *)(image+dos->e_lfanew);
    if(!(dos->e_magic==IMAGE_DOS_SIGNATURE && nt->Signature==IMAGE_NT_SIGNATURE &&
        nt->FileHeader.TimeDateStamp==0x6ABA8552 && nt->OptionalHeader.SizeOfImage==0xB3C0000 &&
        *(uintptr_t *)(image+0x7031328+0x18)==image+0x4D688B0))return 0;
    unsigned char code[256];
    for(unsigned i=0;i<sizeof(purchase_contracts)/sizeof(*purchase_contracts);i++) {
        SIZE_T got=0;unsigned n=purchase_contracts[i].bytes;
        if(n>sizeof(code) || !ReadProcessMemory(GetCurrentProcess(),(void *)(image+purchase_contracts[i].rva),code,n,&got) || got!=n)return 0;
        auth_sha256(code,n,digest);if(memcmp(digest,purchase_contracts[i].digest,32))return 0;
    }
    return *(uintptr_t *)(image+0xAB10750)==image+0x63F8CF8 &&
        *(uintptr_t *)(image+0xAB10770)==image+0x4D6D7F0 && !*(uintptr_t *)(image+0xAB10778) &&
        *(uintptr_t *)(image+0xAB10850)==image+0x63F8CF8 &&
        *(uintptr_t *)(image+0xAB10870)==image+0x4D70270 && !*(uintptr_t *)(image+0xAB10878);
}
static int refresh_input(void)
{
    if(!native_context())return -1;
    DWORD lock=WaitForSingleObject(mutex,0);
    if(lock==WAIT_ABANDONED) { ReleaseMutex(mutex);return 0; }
    if(lock!=WAIT_OBJECT_0)return -1;
    memcpy(input,shared,sizeof(*input));ReleaseMutex(mutex);
    uint64_t now=GetTickCount64();
    return !retired && input->magic==PURCHASE_SHARED_MAGIC && input->bytes==sizeof(*input) &&
        input->enabled && input->heartbeat && now>=input->heartbeat && now-input->heartbeat<=PURCHASE_SHARED_TTL;
}
#include "accounts/purchase_browser.h"
#include "accounts/purchase_paint_native.h"
static int completion_waiting(void *page);
static int quote_ready(void *page)
{
    return page && *(uintptr_t *)page==image+0x7031328 && *((unsigned char *)page+0x3E1) &&
        input->quote.model==*(uint32_t *)((char *)page+0x50C) &&
        purchase_quote_current(&input->quote,&input->account,GetTickCount64()) &&
        input->account.snapshot.credits>=input->quote.price && input->phase!=PURCHASE_PENDING && !completion_waiting(page);
}
static void clear_consent(void)
{
    if(consent_page)native_release(consent_page);consent_page=NULL;
    memset(&consent_quote,0,sizeof(consent_quote));
    memset(&consent_paint,0,sizeof(consent_paint));
}
static void blocked(unsigned error)
{
    if(WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) {
        shared->native_error=error;ReleaseMutex(mutex);
    }
}
#include "accounts/purchase_completion.h"
static void confirm_action(void *page);
static void token_blocked(void *page) { (void)page;blocked(403); }
#include "accounts/purchase_popup.h"
static unsigned char input_action(void *function,void *args)
{
    (void)args;void *page=*(void **)((char *)function+8);
    if(!native_context() || !page || *(uintptr_t *)page!=image+0x7031328)return 1;
    if(!hooked || refresh_input()!=1 || !quote_ready(page)) { blocked(503);return 1; }
    PurchasePaint paint={0};
    if(!purchase_paint_capture(page,&paint) || (paint.kind && !input->paint_supported)) { blocked(403);return 1; }
    clear_consent();consent_page=page;native_retain(page);consent_quote=input->quote;consent_paint=paint;
    if(!popup_show(page,input->quote.price,*(uint32_t *)((char *)page+0x4A4),confirm_action,token_blocked)) {
        clear_consent();blocked(503);
    }
    return 1;
}
static void confirm_action(void *page)
{
    if(!native_context())return;
    PurchasePaint current_paint={0};
    if(refresh_input()!=1 || page!=consent_page || !quote_ready(page) ||
       !purchase_paint_capture(page,&current_paint) || current_paint.kind!=consent_paint.kind || current_paint.index!=consent_paint.index ||
       (consent_paint.kind && !input->paint_supported) ||
       consent_quote.model!=input->quote.model || consent_quote.price!=input->quote.price ||
       consent_quote.catalog_version!=input->quote.catalog_version || consent_quote.revision!=input->quote.revision ||
       !auth_equal(consent_quote.server,input->quote.server,32) ||
       consent_quote.ticket.generation!=input->quote.ticket.generation ||
       !auth_equal(consent_quote.ticket.session,input->quote.ticket.session,16) || submit_serial==UINT64_MAX) {
        blocked(409);return;
    }
    if(WaitForSingleObject(mutex,0)!=WAIT_OBJECT_0)return;
    if(!completion_begin_paint(page,&consent_quote,submit_serial+1,&consent_paint,input->paint_supported)) { ReleaseMutex(mutex);return; }
    shared->native.model=input->quote.model;shared->native.consent=input->quote;
    shared->native.paint=consent_paint;
    shared->native.submit=++submit_serial;shared->native_error=0;
    ReleaseMutex(mutex);clear_consent();
}
static void *input_clone_a(void *source,void *destination)
{
    memcpy(destination,source,16);*(void **)destination=input_shadows[0]+1;return destination;
}
static void *input_clone_b(void *source,void *destination)
{
    memcpy(destination,source,16);*(void **)destination=input_shadows[1]+1;return destination;
}
static int shadow_init(void)
{
    static const uintptr_t expected[2][7]={
        {0x869AB30,0x4DA0B50,0x4DA0B50,0x4DA3930,0x4DA6930,0x42FE80,0x42CA60},
        {0x869AC30,0x4DA1560,0x4DA1560,0x4DA3930,0x4DA6E50,0x42FE80,0x42CA60}};
    for(unsigned i=0;i<2;i++) {
        for(unsigned j=0;j<7;j++) {
            uintptr_t value=*(uintptr_t *)(image+input_tables[i]-8+j*8);
            if(value!=image+expected[i][j])return 0;
            input_shadows[i][j]=value;
        }
        input_shadows[i][1]=input_shadows[i][2]=i ? (uintptr_t)input_clone_b:(uintptr_t)input_clone_a;
        input_shadows[i][3]=(uintptr_t)input_action;
    }
    return 1;
}
/* Only the captured page-owned lists are traversed. Validate a whole snapshot
 * before replacing any callback object's vtable; immutable game tables stay
 * untouched. Copies propagate the private table through both clone slots. */
static int binding_hooks(void *page,int restore)
{
    if(!page || *(uintptr_t *)page!=image+0x7031328)return -1;
    void *functions[256];unsigned kinds[256],matches=0;
    for(unsigned list=0;list<2;list++) {
        uintptr_t offset=list ? 0x2D8:0x2C8,head=0,count=0,node=0,tail=0;
        if(!native_word(NULL,(uintptr_t)page+offset,&head) || !native_word(NULL,(uintptr_t)page+offset+8,&count) || count>128)return -1;
        if(!head && !count)continue;
        if(!account_bar_address(head) || !native_word(NULL,head,&node) || !native_word(NULL,head+8,&tail))return -1;
        uintptr_t previous=head;
        for(unsigned n=0;n<count;n++) {
            uintptr_t next=0,prev=0,function=0,table=0,owner=0;
            if(node==head || !account_bar_address(node) ||
               !native_word(NULL,node,&next) || !native_word(NULL,node+8,&prev) || prev!=previous ||
               !native_word(NULL,node+0x50,&function))return -1;
            if(function) {
                if(!account_bar_address(function) || !native_word(NULL,function,&table))return -1;
                for(unsigned kind=0;kind<2;kind++)if(table==image+input_tables[kind] || table==(uintptr_t)(input_shadows[kind]+1)) {
                    if(!native_word(NULL,function+8,&owner) || owner!=(uintptr_t)page || matches==256)return -1;
                    functions[matches]=(void *)function;kinds[matches++]=kind;break;
                }
            }
            previous=node;node=next;
        }
        if(node!=head || tail!=previous)return -1;
    }
    for(unsigned i=0;i<matches;i++)*(uintptr_t *)functions[i]=restore ? image+input_tables[kinds[i]]:(uintptr_t)(input_shadows[kinds[i]]+1);
    return (int)matches;
}
static int restore_hooks(void)
{
    if(price_page && binding_hooks(price_page,1)<0)return 0;
    hooked=0;return 1;
}
static void restore_price(void)
{
    if(!price_page)return;
    if(*(uint32_t *)((char *)price_page+0x4A0)==projected_price) {
        *(uint32_t *)((char *)price_page+0x4A0)=original_price;
        if(*((unsigned char *)price_page+0x3E1))native_notify(price_page,(void *)(image+0xAB10750));
    }
    if(*(uint32_t *)((char *)price_page+0x4A8)==projected_price) {
        *(uint32_t *)((char *)price_page+0x4A8)=original_tag_price;
        if(*((unsigned char *)price_page+0x3E1))native_notify(price_page,(void *)(image+0xAB10850));
    }
    native_release(price_page);price_page=NULL;
}
typedef struct Work { const void *vtable; } Work;
static Work *clone(Work *,void *);
static void empty(Work *w) { (void)w; }
static void invoke(Work *w)
{
    (void)w;
    if(native_context()) {
        int live=refresh_input();
        if(live<0) { InterlockedExchange(&pending,0);return; }
        uint32_t browse_model=live ? browser_tick():0;
        int browser_restored=live ? 1:browser_retire();
        void *page=native_page();
        uint32_t status=2,error=0;
        unsigned completion_status=completion_tick(live,page);
        /* Native close may detach synchronously. Re-locate before touching
         * page-owned input lists or projecting another price this tick. */
        if(completion_status)page=native_page();
        if(!live) {
            InterlockedExchange(&retired,1);
            /* A popup opened at the projected price must never fall through
             * to a local purchase after producer loss. Keep its guards until
             * the color page leaves, just as garage cleanup waits for detach. */
            if((price_page && (*((unsigned char *)price_page+0x3E1) || !lookup_complete || lookup_registered==price_page)) ||
               (consent_page && (*((unsigned char *)consent_page+0x3E1) || !lookup_complete || lookup_registered==consent_page))) {
                if(price_page && *(uint32_t *)((char *)price_page+0x4A0)==projected_price && projected_price!=original_price) {
                    *(uint32_t *)((char *)price_page+0x4A0)=original_price;
                    if(*((unsigned char *)price_page+0x3E1))native_notify(price_page,(void *)(image+0xAB10750));
                }
                if(price_page && *(uint32_t *)((char *)price_page+0x4A8)==projected_price && projected_price!=original_tag_price) {
                    *(uint32_t *)((char *)price_page+0x4A8)=original_tag_price;
                    if(*((unsigned char *)price_page+0x3E1))native_notify(price_page,(void *)(image+0xAB10850));
                }
                status=7;
            }
            else {
                if(!restore_hooks() || !browser_restored)error=3;
                else { restore_price();clear_consent();status=3; }
            }
        } else if(page) {
            if(price_page!=page) {
                if(!restore_hooks())error=3;
                else { restore_price();clear_consent(); }
            }
            int found=binding_hooks(page,0);if(found<=0)error=4;else hooked=(unsigned)found;
            if(!error) {
                if(!price_page) {
                    price_page=page;native_retain(page);
                    original_price=*(uint32_t *)((char *)page+0x4A0);projected_price=original_price;
                    original_tag_price=*(uint32_t *)((char *)page+0x4A8);
                }
                int quoted=purchase_quote_current(&input->quote,&input->account,GetTickCount64()) &&
                    input->quote.model==*(uint32_t *)((char *)page+0x50C);
                uint32_t price=quoted ? input->quote.price:projected_price;
                if(quoted && (projected_price!=price || *(uint32_t *)((char *)page+0x4A8)!=price)) {
                    projected_price=price;*(uint32_t *)((char *)page+0x4A0)=price;
                    *(uint32_t *)((char *)page+0x4A8)=price;
                    native_notify(page,(void *)(image+0xAB10750));
                    native_notify(page,(void *)(image+0xAB10850));
                }
            }
        } else if(price_page && !*((unsigned char *)price_page+0x3E1) && lookup_complete && lookup_registered!=price_page) {
            if(!restore_hooks())error=3;
            else { restore_price();clear_consent(); }
        }
        if(completion_status && !error)status=completion_status;
        if(WaitForSingleObject(mutex,10)==WAIT_OBJECT_0) {
            shared->native.model=live ? (page ? *(uint32_t *)((char *)page+0x50C):browse_model):0;
            shared->native_status=status;if(error)shared->native_error=error;
            ReleaseMutex(mutex);
        }
    }
    InterlockedExchange(&pending,0);
}
static const void *type(Work *w) { (void)w;return &type; }
static void destroy(Work *w,unsigned char free_memory) { if(free_memory)HeapFree(GetProcessHeap(),0,w); }
static const struct {
    Work *(*clone)(Work *,void *);void (*empty)(Work *);void (*invoke)(Work *);
    const void *(*type)(Work *);void (*destroy)(Work *,unsigned char);
} table={clone,empty,invoke,type,destroy};
static Work *clone(Work *w,void *buffer)
{ (void)w;(void)buffer;Work *copy=HeapAlloc(GetProcessHeap(),0,sizeof(*copy));if(copy)copy->vtable=&table;return copy; }
static void queue(void)
{
    if(InterlockedCompareExchange(&pending,1,0))return;
    struct { Work inline_work;unsigned char storage[0x30];Work *work; } function={.inline_work={&table}};
    function.work=&function.inline_work;
    ((void (*)(void *,unsigned char))(image+0x38D2730))(&function,0);
}
static DWORD WINAPI worker(void *unused)
{
    (void)unused;WCHAR name[96],lock[96];purchase_shared_names(GetCurrentProcessId(),name,lock);
    mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,lock);
    mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
    if(!mutex || !shared)goto done;
    input=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*input));
    if(!input || !guard() || !shadow_init() || !browser_guard() || !completion_guard()) {
        if(WaitForSingleObject(mutex,1000)==WAIT_OBJECT_0) {
            shared->native_status=6;shared->native_error=1;ReleaseMutex(mutex);
        }
        goto done;
    }
    InterlockedExchange(&retired,0);
    for(;;) {
        queue();Sleep(100);
        if(retired && !pending && !hooked && !browser_hooks && !price_page && !consent_page && !purchase_completion.page)break;
    }
done:
    /* If any hook remains, references/input must remain valid until teardown. */
    if(hooked || browser_hooks)return 0;
    if(input)HeapFree(GetProcessHeap(),0,input);input=NULL;
    if(shared)UnmapViewOfFile(shared);shared=NULL;
    if(mapping)CloseHandle(mapping);mapping=NULL;if(mutex)CloseHandle(mutex);mutex=NULL;
    InterlockedExchange(&running,0);return 0;
}
__declspec(dllexport) DWORD WINAPI PurchaseEnable(void *unused)
{
    (void)unused;if(InterlockedCompareExchange(&running,1,0))return retired ? ERROR_BUSY:0;
    HANDLE thread=CreateThread(NULL,0,worker,NULL,0,NULL);
    if(!thread) { InterlockedExchange(&running,0);return GetLastError(); }
    CloseHandle(thread);return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved)
{
    (void)reserved;if(reason==DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);PurchaseEnable(NULL);
    }
    return TRUE;
}
