/* Startup-only save provider. Xbox mode forwards the complete ABI unchanged.
 * Server mode never initializes, downloads, uploads or resets PlayFab saves.
 * The supported DLL supplies only its GRTS XAsync ABI bridge, verified below. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <wincrypt.h>
#include <winhttp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "profiles/save_io.h"
#include "profiles/profile_state.h"
#include "profiles/native_folder.h"
static HMODULE self,original;
static INIT_ONCE config_once=INIT_ONCE_STATIC_INIT;
static BOOL server_mode,configuration_ok;
static LONG initialized,added,busy;
static void *local_user;
static HANDLE state_mapping;static PrivateProfileState *profile_state;
typedef struct { void *async;size_t buffer_size;void *buffer,*context; } ProfileAsyncData;
typedef HRESULT (WINAPI *ProfileProvider)(unsigned,const ProfileAsyncData *);
static HRESULT (WINAPI *async_begin)(void *,void *,void *,const char *,ProfileProvider);
static void (WINAPI *async_complete)(void *,HRESULT,size_t);
static HRESULT (WINAPI *async_status)(void *,BOOL);
static BOOL profile_hex(const WCHAR *p,unsigned n)
{
    if(wcslen(p)!=n)return FALSE;for(unsigned i=0;i<n;i++)if(!((p[i]>=L'0'&&p[i]<=L'9') || (p[i]>=L'a'&&p[i]<=L'f')))return FALSE;return TRUE;
}
static void profile_log(const char *operation,HRESULT result)
{
    WCHAR path[1200];GetModuleFileNameW(self,path,1200);WCHAR *slash=wcsrchr(path,L'\\');if(!slash)return;lstrcpyW(slash+1,L"fh6-profile.log");
    HANDLE file=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_ALWAYS,0,NULL);
    if(file==INVALID_HANDLE_VALUE)return;
    char line[160];int length=snprintf(line,sizeof(line),"PROFILE operation=%s result=%08lx revision=%ld\r\n",operation,(unsigned long)result,profile_revision);
    DWORD written;WriteFile(file,line,length,&written,NULL);CloseHandle(file);
}
static BOOL profile_original_valid(const WCHAR *path)
{
    static const unsigned char expected[32]={0x5a,0xa5,0x3e,0x64,0x3c,0x63,0xed,0xc5,0x08,0x88,0xed,0x2e,0xb1,0xb3,0x67,0x5c,0xb0,0xf7,0x10,0x7d,0x35,0x5c,0xfb,0x1a,0x66,0x2e,0x65,0x26,0xc9,0x84,0x9c,0x44};
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file==INVALID_HANDLE_VALUE)return FALSE;
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;unsigned char data[16384],digest[32];DWORD got=0,length=32;
    BOOL ok=CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT) && CryptCreateHash(provider,CALG_SHA_256,0,0,&hash);
    while(ok) { if(!ReadFile(file,data,sizeof(data),&got,NULL)) { ok=FALSE;break; }if(!got)break;ok=CryptHashData(hash,data,got,0); }
    ok=ok && CryptGetHashParam(hash,HP_HASHVAL,digest,&length,0) && length==32 && !memcmp(digest,expected,32);
    if(hash)CryptDestroyHash(hash);if(provider)CryptReleaseContext(provider,0);CloseHandle(file);return ok;
}
static BOOL CALLBACK profile_config(PINIT_ONCE once,void *parameter,void **context)
{
    (void)once;(void)parameter;(void)context;
    WCHAR path[1200],ini[1200],mode[32],url[1024],token[80],room[48];
    if(!GetModuleFileNameW(self,path,1200))return TRUE;
    WCHAR *slash=wcsrchr(path,L'\\');if(!slash)return TRUE;
    lstrcpyW(slash+1,L"fh6-server-profile.ini");lstrcpyW(ini,path);
    GetPrivateProfileStringW(L"profile",L"mode",L"xbox",mode,32,ini);
    server_mode=wcscmp(mode,L"xbox")!=0;
    lstrcpyW(slash+1,L"PlayFabGameSave_xbox.dll");
    if(server_mode && (wcscmp(mode,L"server") || !profile_original_valid(path))) { profile_log("unsupported-original",E_FAIL);return TRUE; }
    original=LoadLibraryW(path);if(!original) { profile_log("original-load",HRESULT_FROM_WIN32(GetLastError()));return TRUE; }
    if(!server_mode) { configuration_ok=TRUE;return TRUE; }
    GetPrivateProfileStringW(L"profile",L"endpoint",L"",url,1024,ini);
    GetPrivateProfileStringW(L"profile",L"token",L"",token,80,ini);
    GetPrivateProfileStringW(L"profile",L"room",L"",room,48,ini);
    GetPrivateProfileStringW(L"profile",L"cache",L"",profile_cache,1024,ini);
    if(!profile_hex(token,64) || !profile_hex(room,32) || wcslen(profile_cache)>900 ||
       wcslen(profile_cache)<4 || profile_cache[1]!=L':' || profile_cache[2]!=L'\\') { profile_log("invalid-settings",E_INVALIDARG);return TRUE; }
    WCHAR canonical[1024];if(!GetFullPathNameW(profile_cache,1024,canonical,NULL) || wcscmp(canonical,profile_cache)) { profile_log("invalid-cache",E_INVALIDARG);return TRUE; }
    URL_COMPONENTS parts={.dwStructSize=sizeof(parts),.lpszHostName=profile_host,.dwHostNameLength=256,
        .lpszUrlPath=profile_route,.dwUrlPathLength=512,.dwUserNameLength=(DWORD)-1,.dwPasswordLength=(DWORD)-1,.dwExtraInfoLength=(DWORD)-1};
    if(!WinHttpCrackUrl(url,0,0,&parts) || parts.dwUserNameLength || parts.dwPasswordLength || parts.dwExtraInfoLength ||
       (parts.nScheme!=INTERNET_SCHEME_HTTP && parts.nScheme!=INTERNET_SCHEME_HTTPS) || wcscmp(profile_route,L"/v1/profile")) { profile_log("invalid-endpoint",E_INVALIDARG);return TRUE; }
    profile_port=parts.nPort;profile_flags=parts.nScheme==INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE:0;
    swprintf(profile_headers,512,L"Authorization: Bearer %ls\r\nX-Room-Key: %ls\r\n",token,room);
    WCHAR mapping_name[96];profile_state_name(mapping_name,GetCurrentProcessId());
    state_mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(PrivateProfileState),mapping_name);
    if(!state_mapping || GetLastError()==ERROR_ALREADY_EXISTS)return TRUE;
    profile_state=MapViewOfFile(state_mapping,FILE_MAP_WRITE,0,0,sizeof(PrivateProfileState));if(!profile_state)return TRUE;
    profile_state->magic=PROFILE_STATE_MAGIC;profile_state->ready=0;
    for(unsigned i=0;i<16;i++) {
        unsigned byte=0;for(unsigned j=0;j<2;j++) { WCHAR c=room[i*2+j];byte=byte*16+(c<=L'9' ? c-L'0':c-L'a'+10); }profile_state->room[i]=(unsigned char)byte;
    }
    async_begin=(void *)((unsigned char *)original+0x99794);
    async_complete=(void *)((unsigned char *)original+0x99898);
    async_status=(void *)((unsigned char *)original+0x99990);
    configuration_ok=TRUE;return TRUE;
}
typedef struct { void *async,*user;unsigned operation;volatile LONG cancelled,references,cleanup_claimed; } ProfileOperation;
static void profile_operation_release(ProfileOperation *op)
{ if(!InterlockedDecrement(&op->references))HeapFree(GetProcessHeap(),0,op); }
static DWORD WINAPI profile_worker(void *parameter)
{
    ProfileOperation *op=parameter;unsigned operation=op->operation;void *async=op->async;
    HRESULT result=S_OK;
    if(operation==0) {
        result=profile_transfer(FALSE);
        if(SUCCEEDED(result) && !InterlockedCompareExchange(&op->cancelled,0,0)) {
            local_user=op->user;InterlockedExchange(&added,1);InterlockedExchange(&profile_state->ready,1);
        }
    }
    else if(operation==1 || (operation==3 && added))result=profile_transfer(TRUE);
    if(operation==3 && SUCCEEDED(result)) { InterlockedExchange(&profile_state->ready,0);InterlockedExchange(&added,0);InterlockedExchange(&initialized,0);local_user=NULL; }
    if(InterlockedCompareExchange(&op->cancelled,0,0))result=E_ABORT;
    profile_log(operation==0 ? "download":operation==1 ? "upload":operation==3 ? "close":"description",result);
    InterlockedExchange(&busy,0);
    /* Complete may synchronously free op through the provider's Cleanup. */
    async_complete(async,result,0);return 0;
}
static HRESULT WINAPI profile_provider(unsigned operation,const ProfileAsyncData *data)
{
    ProfileOperation *op=data->context;
    if(operation==0) {
        HANDLE thread=CreateThread(NULL,0,profile_worker,op,0,NULL);
        if(!thread) { HRESULT error=HRESULT_FROM_WIN32(GetLastError());InterlockedExchange(&busy,0);async_complete(data->async,error,0);return S_OK; }
        CloseHandle(thread);
    }else if(operation==3)InterlockedExchange(&op->cancelled,1);
    else if(operation==4 && !InterlockedCompareExchange(&op->cleanup_claimed,1,0))profile_operation_release(op);
    return S_OK;
}
static HRESULT profile_start(void *async,unsigned operation,void *user)
{
    if(!async)return E_INVALIDARG;
    if(InterlockedCompareExchange(&busy,1,0))return (HRESULT)0x89237009;
    ProfileOperation *op=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*op));
    if(!op) { InterlockedExchange(&busy,0);return E_OUTOFMEMORY; }
    op->async=async;op->operation=operation;op->user=user;op->references=2;
    HRESULT result=async_begin(async,op,(void *)profile_start,"FH6PrivateSave",profile_provider);
    if(FAILED(result)) {
        InterlockedExchange(&busy,0);
        if(!InterlockedCompareExchange(&op->cleanup_claimed,1,0))profile_operation_release(op);
    }
    profile_operation_release(op);
    return result;
}
static HRESULT WINAPI profile_fail(void) { return E_FAIL; }
static HRESULT WINAPI profile_noop(void) { return S_OK; }
static HRESULT WINAPI profile_unsupported(void) { return E_NOTIMPL; }
static HRESULT WINAPI profile_initialize(const void *args)
{
    if(!args)return E_INVALIDARG;
    if(InterlockedCompareExchange(&initialized,1,0))return (HRESULT)0x89237001;
    if(!profile_root_redirect(args)) { InterlockedExchange(&initialized,0);profile_log("native-private-root-route",E_FAIL);return E_FAIL; }
    if(profile_root_shadow)profile_log("native-private-root-route",S_OK);
    /* Our XAsync bridge belongs to the preserved DLL's private GRTS runtime.
     * The game initializes its own runtime; it must not have to initialize ours.
     * This entry is pinned by profile_original_valid's complete DLL hash. */
    HRESULT result=((HRESULT (WINAPI *)(ULONG_PTR,void *))((unsigned char *)original+0x98938))(0,NULL);
    profile_log("initialize-async-runtime",result);
    if(FAILED(result)) { InterlockedExchange(&initialized,0);return result; }
    profile_log("initialize-server",S_OK);return S_OK;
}
static HRESULT WINAPI profile_add(void *user,unsigned options,void *async)
{
    if(!initialized)return (HRESULT)0x89237000;
    if(!user || options>2)return E_INVALIDARG;
    if(added)return (HRESULT)0x89237002;
    /* No eligible history exists in this snapshot backend. Match SDK recovery
     * fallback: sync the latest version, without pretending a rollback occurred. */
    if(options)profile_log("recovery-no-history-sync-latest",S_OK);
    return profile_start(async,0,user);
}
static HRESULT profile_user(void *user)
{ return !initialized ? (HRESULT)0x89237000:!added || user!=local_user ? (HRESULT)0x89237003:S_OK; }
static HRESULT WINAPI profile_get_folder(void *user,size_t capacity,char *out,size_t *used)
{
    HRESULT result=profile_user(user);if(FAILED(result))return result;
    int required=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,profile_folder,-1,NULL,0,NULL,NULL);
    if(!required)return E_FAIL;if(used)*used=(size_t)required;
    if(!out || capacity<(size_t)required)return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    return WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,profile_folder,-1,out,(int)capacity,NULL,NULL) ? S_OK:E_FAIL;
}
static HRESULT WINAPI profile_size(void *user,uint64_t *out)
{
    HRESULT result=profile_user(user);if(FAILED(result))return result;if(!out)return E_INVALIDARG;
    uint64_t size=0;unsigned count=0;
    result=profile_measure(profile_folder,&size,&count,0) ? S_OK:E_FAIL;
    if(SUCCEEDED(result))*out=size;profile_log("folder-size-result",result);return result;
}
static HRESULT WINAPI profile_quota(void *user,int64_t *out)
{ uint64_t size;HRESULT result=profile_size(user,&size);if(SUCCEEDED(result)) { if(!out)return E_INVALIDARG;*out=PROFILE_LIMIT-(int64_t)size; }return result; }
static HRESULT WINAPI profile_connected(void *user,unsigned char *out)
{ HRESULT result=profile_user(user);if(SUCCEEDED(result)) { if(!out)return E_INVALIDARG;*out=TRUE; }return result; }
static HRESULT WINAPI profile_upload(void *user,unsigned options,void *async)
{ (void)options;HRESULT result=profile_user(user);return FAILED(result) ? result:profile_start(async,1,user); }
static HRESULT WINAPI profile_description(void *user,const char *text,void *async)
{ (void)text;HRESULT result=profile_user(user);return FAILED(result) ? result:profile_start(async,2,user); }
static HRESULT WINAPI profile_uninitialize(void *async)
{ return initialized ? profile_start(async,3,NULL):(HRESULT)0x89237000; }
static HRESULT WINAPI profile_result(void *async) { return async ? async_status(async,FALSE):E_INVALIDARG; }
#include "profile_exports.h"
void *profile_resolve(unsigned index,void *caller_context,void *caller_return)
{
    InitOnceExecuteOnce(&config_once,profile_config,NULL,NULL);
    if(!configuration_ok || index>=sizeof(profile_export_names)/sizeof(*profile_export_names))return (void *)profile_fail;
    if(!server_mode) { void *p=(void *)GetProcAddress(original,profile_export_names[index]);return p ? p:(void *)profile_fail; }
    if(!strcmp(profile_export_names[index],"PFGameSaveFilesInitialize")) {
        profile_root_context=caller_context;profile_root_return=caller_return;profile_root_thread=GetCurrentThreadId();
    }
    profile_log(profile_export_names[index],profile_handlers[index]==(void *)profile_unsupported ? E_NOTIMPL:S_OK);
    return profile_handlers[index];
}
BOOL WINAPI entry(HINSTANCE instance,DWORD reason,void *reserved)
{ (void)reserved;if(reason==DLL_PROCESS_ATTACH) { self=instance;DisableThreadLibraryCalls(instance); }return TRUE; }
