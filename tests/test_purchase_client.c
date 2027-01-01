/* Actual Windows wire/journal APIs. Disposable files only: no network,
 * game discovery, DLL loading, native UI, or game-process access. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "accounts/purchase_journal.h"
/* The bundled Wine headers omit this public kernel32 declaration. */
WINBASEAPI BOOL WINAPI GetProcessHandleCount(HANDLE,PDWORD);

#define check(value) do { if(!(value)) { \
    printf("purchase client fixture failed at line %u\n",(unsigned)__LINE__); \
    fflush(NULL);ExitProcess(2); } } while(0)

static const unsigned char session_a[16]={1},session_b[16]={2},room_a[16]={3},room_b[16]={4};
static const unsigned char server_a[32]={5},server_b[32]={6},nonce_a[16]={7},nonce_b[16]={8},request_id[16]={9};
static char account[ACCOUNT_HASH_BYTES];
static void account_ready(AccountView *v,const unsigned char session[16],const unsigned char room[16],uint64_t revision,uint64_t now)
{
    AccountSnapshot snapshot={.schema=1,.revision=revision,.credits=98456,.xp=2000,.level=3,.xp_per_level=1000,.name="Purchase Fixture"};
    memcpy(snapshot.account,account,sizeof(account));
    check(account_view_begin(v,session,room,account));
    check(account_view_offer(v,v->generation,session,&snapshot,now));
}
/* Construct independent protocol bytes, rather than calling the request writer
 * to generate the replies that are supposed to validate it. */
static void quote_reply(unsigned char out[100],const AccountView *v,const unsigned char nonce[16],unsigned status,uint32_t model,
                        uint32_t price,uint64_t version,uint64_t revision,const unsigned char server[32])
{
    memset(out,0,100);memcpy(out,"FH6PCV01",8);memcpy(out+8,v->session,16);memcpy(out+24,nonce,16);
    auth_put32(out+40,status);auth_put32(out+44,model);auth_put32(out+48,price);
    auth_put64(out+52,version);auth_put64(out+60,revision);memcpy(out+68,server,32);
}
static void receipt_reply(unsigned char out[76],const unsigned char session[16],const unsigned char id[16],unsigned status)
{
    memset(out,0,76);memcpy(out,"FH6PBV01",8);memcpy(out+8,session,16);memcpy(out+24,id,16);
    auth_put32(out+40,status);auth_put32(out+44,4147);
    if(!status) { out[48]=10;auth_put64(out+64,3);auth_put32(out+72,73456); }
}
static PurchaseIntent wire_scenarios(void)
{
    AccountView view={0};account_ready(&view,session_a,room_a,2,10000);
    PurchaseQuote quote={0};PurchaseIntent intent={0};unsigned char request[28],reply[100],receipt[76];
    check(purchase_quote_request(&quote,&view,4147,nonce_a,request));
    check(!memcmp(request,"FH6PCQ01",8) && !memcmp(request+8,nonce_a,16) && auth_u32(request+24)==4147);
    quote_reply(reply,&view,nonce_a,0,4147,25000,11,2,server_a);
    reply[24]^=1;check(!purchase_quote_receive(&quote,&view,reply,sizeof(reply),10000));reply[24]^=1;
    reply[8]^=1;check(!purchase_quote_receive(&quote,&view,reply,sizeof(reply),10000));reply[8]^=1;
    reply[44]^=1;check(!purchase_quote_receive(&quote,&view,reply,sizeof(reply),10000));reply[44]^=1;
    memset(reply+68,0,32);check(!purchase_quote_receive(&quote,&view,reply,sizeof(reply),10000));memcpy(reply+68,server_a,32);
    check(!purchase_quote_receive(&quote,&view,reply,68,10000));
    check(purchase_quote_receive(&quote,&view,reply,sizeof(reply),10000));
    check(purchase_quote_current(&quote,&view,10000));
    uint64_t deadline=quote.deadline;
    check(purchase_quote_request(&quote,&view,4147,nonce_b,request));
    check(quote.pending && quote.ready && quote.price==25000 && quote.deadline==deadline);
    check(purchase_quote_current(&quote,&view,11000));
    check(!purchase_quote_current(&quote,&view,deadline));
    check(!purchase_intent_begin(&intent,&quote,&view,request_id,deadline));
    check(purchase_intent_begin(&intent,&quote,&view,request_id,11000));
    check(auth_u64(intent.request+24)==2 && auth_u64(intent.request+32)==11 && auth_u32(intent.request+40)==4147);
    check(!memcmp(intent.request,"FH6PBQ01",8) && !memcmp(intent.request+8,request_id,16));
    check(!purchase_intent_begin(&intent,&quote,&view,nonce_a,11000)); /* A pending buy cannot be replaced. */
    unsigned char exact[44];memcpy(exact,intent.request,sizeof(exact));
    receipt_reply(receipt,session_a,request_id,0);
    receipt[8]^=1;check(!purchase_intent_receive(&intent,session_a,receipt,sizeof(receipt)));receipt[8]^=1;
    receipt[24]^=1;check(!purchase_intent_receive(&intent,session_a,receipt,sizeof(receipt)));receipt[24]^=1;
    receipt[44]^=1;check(!purchase_intent_receive(&intent,session_a,receipt,sizeof(receipt)));receipt[44]^=1;
    auth_put64(receipt+64,4);check(!purchase_intent_receive(&intent,session_a,receipt,sizeof(receipt)));
    receipt_reply(receipt,session_a,request_id,503);
    check(purchase_intent_receive(&intent,session_a,receipt,sizeof(receipt)));
    check(intent.active && !intent.received && intent.status==503 && !memcmp(exact,intent.request,sizeof(exact)));
    /* Consent is invalidated by model/account revision/session transitions. */
    check(purchase_quote_request(&quote,&view,3176,nonce_a,request));check(!quote.ready);
    quote_reply(reply,&view,nonce_a,0,3176,25000,11,2,server_a);
    check(purchase_quote_receive(&quote,&view,reply,sizeof(reply),10000));
    view.snapshot.revision=3;check(!purchase_quote_current(&quote,&view,10001));
    check(purchase_quote_request(&quote,&view,3176,nonce_b,request));check(!quote.ready);
    quote_reply(reply,&view,nonce_b,503,3176,0,0,0,(const unsigned char[32]){0});
    check(purchase_quote_receive(&quote,&view,reply,sizeof(reply),10001));check(!quote.ready && quote.status==503);
    check(purchase_quote_request(&quote,&view,3176,nonce_a,request));
    account_view_leave(&view);account_ready(&view,session_b,room_b,3,10002);
    quote_reply(reply,&view,nonce_a,0,3176,25000,11,3,server_a);
    check(!purchase_quote_receive(&quote,&view,reply,sizeof(reply),10002));
    return intent;
}
static void write_file(const WCHAR *path,const void *data,DWORD bytes)
{
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    DWORD done=0;check(file!=INVALID_HANDLE_VALUE && WriteFile(file,data,bytes,&done,NULL) && done==bytes && FlushFileBuffers(file));
    check(CloseHandle(file));
}
static void clean_root(const WCHAR *root)
{
    WCHAR pattern[1200];swprintf(pattern,1200,L"%ls\\*",root);
    WIN32_FIND_DATAW item;HANDLE find=FindFirstFileW(pattern,&item);check(find!=INVALID_HANDLE_VALUE);
    do {
        if(!wcscmp(item.cFileName,L".") || !wcscmp(item.cFileName,L".."))continue;
        check(!(item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY));
        WCHAR path[1200];swprintf(path,1200,L"%ls\\%ls",root,item.cFileName);check(DeleteFileW(path));
    }while(FindNextFileW(find,&item));
    check(GetLastError()==ERROR_NO_MORE_FILES);check(FindClose(find));check(RemoveDirectoryW(root));
}
static void journal_scenarios(PurchaseIntent intent)
{
    WCHAR temporary[1024],root[1200];DWORD n=GetTempPathW(1024,temporary);check(n && n<1024);
    swprintf(root,1200,L"%lsfh6-purchase-fixture-%lu-%llu",temporary,GetCurrentProcessId(),GetTickCount64());
    check(CreateDirectoryW(root,NULL));
    DWORD before=0,after=0;check(GetProcessHandleCount(GetCurrentProcess(),&before));
    PurchaseJournal journal={0},contender={0};
    check(purchase_journal_open(&journal,root,server_a,account));check(!journal.pending);
    check(!purchase_journal_open(&contender,root,server_a,account) && !contender.lock);
    check(purchase_journal_store(&journal,intent.request));
    check(purchase_journal_store(&journal,intent.request)); /* Uncertain resend is the same durable request. */
    unsigned char other[44];memcpy(other,intent.request,sizeof(other));other[8]^=1;
    check(!purchase_journal_store(&journal,other) && journal.pending && !memcmp(journal.request,intent.request,44));
    WCHAR path[1200];wcscpy(path,journal.path);purchase_journal_close(&journal);
    /* Reconnect after server restart: room and session change, namespace and
     * account stay stable, and the exact first buy is replayed, not rebuilt. */
    AccountView reconnected={0};account_ready(&reconnected,session_b,room_b,2,20000);
    check(purchase_journal_open(&journal,root,server_a,reconnected.account));
    check(!wcscmp(path,journal.path) && journal.pending && !memcmp(journal.request,intent.request,44));
    PurchaseIntent replay={0};check(purchase_intent_load(&replay,journal.request));
    unsigned char receipt[76];receipt_reply(receipt,session_a,request_id,0);
    check(!purchase_intent_receive(&replay,reconnected.session,receipt,sizeof(receipt)));
    receipt_reply(receipt,session_b,request_id,0);
    check(purchase_intent_receive(&replay,reconnected.session,receipt,sizeof(receipt)));
    check(replay.received && !replay.status && replay.committed_revision==3 && replay.credits==73456 && replay.instance[0]==10);
    check(!purchase_intent_receive(&replay,reconnected.session,receipt,sizeof(receipt))); /* Receipt consumed once. */
    check(!purchase_journal_complete(&journal,other));
    check(purchase_journal_complete(&journal,replay.request));check(!journal.pending);
    purchase_journal_close(&journal);
    check(purchase_journal_open(&journal,root,server_a,account) && !journal.pending);
    /* A durable write failure cannot permit a new request or erase the last
     * committed journal state. Hold the destination against atomic replacement. */
    HANDLE blocked=CreateFileW(journal.path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    check(blocked!=INVALID_HANDLE_VALUE);
    check(!purchase_journal_store(&journal,intent.request) && journal.failed && !journal.pending);
    check(!purchase_journal_store(&journal,other));
    purchase_journal_close(&journal);check(CloseHandle(blocked));
    check(purchase_journal_open(&journal,root,server_a,account) && !journal.pending && !journal.failed);
    check(purchase_journal_store(&journal,intent.request));purchase_journal_close(&journal);
    check(purchase_journal_open(&journal,root,server_b,account) && !journal.pending);
    check(wcscmp(path,journal.path));purchase_journal_close(&journal); /* Another server cannot inherit the pending buy. */
    check(purchase_journal_open(&journal,root,server_a,account) && journal.pending);
    check(purchase_journal_complete(&journal,intent.request));purchase_journal_close(&journal);
    /* V1 room-scoped unresolved transactions must never be silently forgotten. */
    unsigned char legacy[168]={0};memcpy(legacy,"FH6PJR01",8);memcpy(legacy+8,room_a,16);
    memcpy(legacy+24,account,64);auth_put32(legacy+88,1);memcpy(legacy+92,intent.request,44);auth_sha256(legacy,136,legacy+136);
    WCHAR old[1200];swprintf(old,1200,L"%ls\\purchase-legacy.bin",root);write_file(old,legacy,sizeof(legacy));
    check(!purchase_journal_open(&journal,root,server_a,account) && !journal.lock);
    check(DeleteFileW(old));
    /* Malformed durable state blocks rather than generating a fresh request. */
    unsigned char corrupt[184]={0};memcpy(corrupt,"FH6PJR02",8);write_file(path,corrupt,sizeof(corrupt));
    check(!purchase_journal_open(&journal,root,server_a,account) && !journal.lock);
    check(GetProcessHandleCount(GetCurrentProcess(),&after) && before==after);
    clean_root(root);
}
void entry(void)
{
    memset(account,'a',64);account[64]=0;
    PurchaseIntent intent=wire_scenarios();journal_scenarios(intent);
    puts("PURCHASE_CLIENT_FIXTURE=PASS quote-consent/expiry/refresh/receipt-identity/uncertain-retry/restart-scope/atomic-journal/legacy-refusal/handles");
    ExitProcess(0);
}
