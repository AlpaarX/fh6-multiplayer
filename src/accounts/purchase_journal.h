#pragma once
/* Host-process journal. Write/flush/rename BEFORE sending a buy. Session loss
 * only closes the handle; a pending exact request survives for receipt replay.
 * The scope contains a stable server namespace and account hash, never an
 * authentication secret. It survives room/session rotation on server restart. */
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include "accounts/purchase_wire.h"
enum { PURCHASE_JOURNAL_BYTES=196,PURCHASE_JOURNAL_V2_BYTES=184,PURCHASE_JOURNAL_PATH=1200 };
typedef struct {
    HANDLE lock;
    WCHAR path[PURCHASE_JOURNAL_PATH];
    unsigned char server[32],request[PURCHASE_BUY_MAX_REQUEST];
    char account[ACCOUNT_HASH_BYTES];
    unsigned opened,pending,failed,request_bytes;
} PurchaseJournal;
static int purchase_journal_directory(const WCHAR *path)
{
    size_t size=wcslen(path);if(size<3 || size>=PURCHASE_JOURNAL_PATH-180)return 0;
    WCHAR parent[PURCHASE_JOURNAL_PATH];memcpy(parent,path,(size+1)*sizeof(WCHAR));
    for(size_t i=3;i<=size;i++)if(!parent[i] || parent[i]==L'\\' || parent[i]==L'/') {
        WCHAR c=parent[i];parent[i]=0;
        BOOL made=CreateDirectoryW(parent,NULL) || GetLastError()==ERROR_ALREADY_EXISTS;
        DWORD attr=GetFileAttributesW(parent);parent[i]=c;
        if(!made || attr==INVALID_FILE_ATTRIBUTES || !(attr&FILE_ATTRIBUTE_DIRECTORY) ||
           (attr&FILE_ATTRIBUTE_REPARSE_POINT))return 0;
    }
    return 1;
}
static void purchase_journal_record(const PurchaseJournal *j,unsigned char out[PURCHASE_JOURNAL_BYTES],const unsigned char *request,unsigned bytes)
{
    memset(out,0,PURCHASE_JOURNAL_BYTES);memcpy(out,"FH6PJR03",8);memcpy(out+8,j->server,32);memcpy(out+40,j->account,64);
    auth_put32(out+104,request!=NULL);auth_put32(out+108,request ? bytes:0);
    if(request)memcpy(out+112,request,bytes);
    auth_sha256(out,164,out+164);
}
static int purchase_journal_replace_bytes(PurchaseJournal *j,const unsigned char *request,unsigned bytes)
{
    if(!j->opened || j->failed || (request && bytes!=PURCHASE_BUY_REQUEST && bytes!=PURCHASE_BUY_PAINT_REQUEST) || (!request && bytes))return 0;
    unsigned char record[PURCHASE_JOURNAL_BYTES];purchase_journal_record(j,record,request,bytes);
    WCHAR temp[PURCHASE_JOURNAL_PATH];
    int count=swprintf(temp,PURCHASE_JOURNAL_PATH,L"%ls.new-%lu-%llu",j->path,GetCurrentProcessId(),GetTickCount64());
    if(count<0 || count>=PURCHASE_JOURNAL_PATH) { j->failed=1;return 0; }
    HANDLE file=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH,NULL);
    if(file==INVALID_HANDLE_VALUE) { j->failed=1;return 0; }
    DWORD written=0;BOOL ok=WriteFile(file,record,sizeof(record),&written,NULL) && written==sizeof(record) && FlushFileBuffers(file);
    if(!CloseHandle(file))ok=FALSE;
    if(ok)ok=MoveFileExW(temp,j->path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    /* A failed durable transition forbids new requests until close/reopen has
     * re-read the file. Do not guess whether a failed rename reached disk. */
    if(!ok) { DeleteFileW(temp);j->failed=1;return 0; }
    j->pending=request!=NULL;j->request_bytes=request ? bytes:0;memset(j->request,0,sizeof(j->request));
    if(request)memcpy(j->request,request,bytes);
    return 1;
}
static void purchase_journal_close(PurchaseJournal *j)
{
    if(j->lock && j->lock!=INVALID_HANDLE_VALUE)CloseHandle(j->lock);
    memset(j,0,sizeof(*j));
}
static int purchase_journal_legacy_clear(const WCHAR *root,const char *account)
{
    /* V1 used a transient room key, so its server namespace cannot be recovered
     * safely. Refuse pending records rather than silently starting a new buy.
     * This bounded scan touches only this journal's own named files. */
    WCHAR pattern[PURCHASE_JOURNAL_PATH];swprintf(pattern,PURCHASE_JOURNAL_PATH,L"%ls\\purchase-*.bin",root);
    WIN32_FIND_DATAW item;HANDLE find=FindFirstFileW(pattern,&item);
    if(find==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
    unsigned count=0;BOOL ok=TRUE;
    do {
        if(++count>256 || item.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) { ok=FALSE;break; }
        WCHAR path[PURCHASE_JOURNAL_PATH];swprintf(path,PURCHASE_JOURNAL_PATH,L"%ls\\%ls",root,item.cFileName);
        HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
        unsigned char raw[168];DWORD got=0;
        if(file==INVALID_HANDLE_VALUE) { ok=FALSE;break; }
        BOOL read=ReadFile(file,raw,sizeof(raw),&got,NULL);CloseHandle(file);
        if(!read || got<8) { ok=FALSE;break; }
        if(memcmp(raw,"FH6PJR01",8))continue;
        if(got!=sizeof(raw)) { ok=FALSE;break; }
        if(memcmp(raw+24,account,64))continue;
        unsigned char hash[32];auth_sha256(raw,136,hash);
        if(!auth_equal(hash,raw+136,32) || auth_u32(raw+88)!=0) { ok=FALSE;break; }
    }while(FindNextFileW(find,&item));
    if(ok && GetLastError()!=ERROR_NO_MORE_FILES)ok=FALSE;
    FindClose(find);return ok;
}
static int purchase_journal_open(PurchaseJournal *j,const WCHAR *root,const unsigned char server[32],const char *account)
{
    if(j->lock || j->opened || !auth_nonzero(server,32) || !account_hash_valid(account) || !purchase_journal_directory(root) ||
       !purchase_journal_legacy_clear(root,account))return 0;
    unsigned char scope[96],digest[32];WCHAR hex[65];static const WCHAR digits[]=L"0123456789abcdef";
    memcpy(scope,server,32);memcpy(scope+32,account,64);auth_sha256(scope,sizeof(scope),digest);
    for(unsigned i=0;i<32;i++) { hex[2*i]=digits[digest[i]>>4];hex[2*i+1]=digits[digest[i]&15]; }hex[64]=0;
    PurchaseJournal opened={0};memcpy(opened.server,server,32);memcpy(opened.account,account,ACCOUNT_HASH_BYTES);
    swprintf(opened.path,PURCHASE_JOURNAL_PATH,L"%ls\\purchase-%ls.bin",root,hex);
    WCHAR lock[PURCHASE_JOURNAL_PATH];swprintf(lock,PURCHASE_JOURNAL_PATH,L"%ls.lock",opened.path);
    opened.lock=CreateFileW(lock,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(opened.lock==INVALID_HANDLE_VALUE)return 0;
    opened.opened=1;
    HANDLE file=CreateFileW(opened.path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) {
        if(GetLastError()!=ERROR_FILE_NOT_FOUND)goto fail;
        *j=opened;return 1;
    }
    unsigned char raw[PURCHASE_JOURNAL_BYTES]={0},expected[PURCHASE_JOURNAL_BYTES];DWORD got=0;LARGE_INTEGER size;
    BOOL ok=GetFileSizeEx(file,&size) && (size.QuadPart==sizeof(raw) || size.QuadPart==PURCHASE_JOURNAL_V2_BYTES) &&
        ReadFile(file,raw,(DWORD)size.QuadPart,&got,NULL) && got==(DWORD)size.QuadPart;
    CloseHandle(file);
    if(!ok || auth_u32(raw+104)>1)goto fail;
    PurchaseIntent intent={0};unsigned pending=auth_u32(raw+104),bytes=0,offset=0;
    if(got==PURCHASE_JOURNAL_V2_BYTES) {
        /* Replay the original 44-byte request exactly; adding default paint
         * would change its committed idempotency fingerprint. */
        offset=108;bytes=pending ? PURCHASE_BUY_REQUEST:0;
        memset(expected,0,PURCHASE_JOURNAL_V2_BYTES);memcpy(expected,"FH6PJR02",8);
        memcpy(expected+8,opened.server,32);memcpy(expected+40,opened.account,64);auth_put32(expected+104,pending);
        if(pending)memcpy(expected+108,raw+108,PURCHASE_BUY_REQUEST);
        auth_sha256(expected,152,expected+152);
        if(!auth_equal(raw,expected,PURCHASE_JOURNAL_V2_BYTES))goto fail;
    } else {
        offset=112;bytes=auth_u32(raw+108);
        if((pending && bytes!=PURCHASE_BUY_REQUEST && bytes!=PURCHASE_BUY_PAINT_REQUEST) || (!pending && bytes))goto fail;
        purchase_journal_record(&opened,expected,pending ? raw+offset:NULL,bytes);
        if(!auth_equal(raw,expected,sizeof(raw)))goto fail;
    }
    if(pending && !purchase_intent_load_bytes(&intent,raw+offset,bytes))goto fail;
    opened.pending=pending;opened.request_bytes=bytes;if(pending)memcpy(opened.request,raw+offset,bytes);
    *j=opened;return 1;
fail:
    purchase_journal_close(&opened);return 0;
}
static int purchase_journal_store_bytes(PurchaseJournal *j,const unsigned char *request,unsigned bytes)
{
    PurchaseIntent intent={0};if(!j->opened || j->failed || !purchase_intent_load_bytes(&intent,request,bytes))return 0;
    if(j->pending)return j->request_bytes==bytes && auth_equal(j->request,request,bytes);
    return purchase_journal_replace_bytes(j,request,bytes);
}
static inline int purchase_journal_store(PurchaseJournal *j,const unsigned char request[PURCHASE_BUY_REQUEST])
{ return purchase_journal_store_bytes(j,request,PURCHASE_BUY_REQUEST); }
static int purchase_journal_complete_bytes(PurchaseJournal *j,const unsigned char *request,unsigned bytes)
{
    if(!j->opened || j->failed || !j->pending || j->request_bytes!=bytes || !auth_equal(j->request,request,bytes))return 0;
    return purchase_journal_replace_bytes(j,NULL,0);
}
static inline int purchase_journal_complete(PurchaseJournal *j,const unsigned char request[PURCHASE_BUY_REQUEST])
{ return purchase_journal_complete_bytes(j,request,PURCHASE_BUY_REQUEST); }
