#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "profiles/profile_session.h"
#include "profiles/native_folder.h"
static BOOL WINAPI fixture_caller_manages_root(void *unused) { (void)unused;return FALSE; }
static BOOL fixture_private_root(void)
{
    void *table[43]={0};for(unsigned i=1;i<43;i++)table[i]=(void *)fixture_caller_manages_root;
    table[0]=(void *)0x1234;void **owner=table+1;
    BOOL ok=!((BOOL (WINAPI *)(void *))owner[38])(&owner) && !profile_root_install(&owner,table+1,38);
    ok=ok && profile_root_install(&owner,table+1,42) && owner!=table+1 &&
        ((BOOL (WINAPI *)(void *))owner[38])(&owner) && owner[-1]==table[0];
    for(unsigned i=0;i<42;i++)if(i!=38)ok=ok && owner[i]==table[i+1];
    /* An unrelated instance and the original table keep their own root mode. */
    ok=ok && !((BOOL (WINAPI *)(void *))table[39])(&owner);
    owner=table+1;VirtualFree(profile_root_shadow,0,MEM_RELEASE);profile_root_shadow=profile_root_owner=NULL;
    puts(ok ? "PROFILE_PRIVATE_ROOT_INSTANCE_ROUTE_ORIGINAL_METHODS_AND_TABLE_PRESERVED=PASS":"PROFILE_PRIVATE_ROOT_INSTANCE_ROUTE=FAIL");
    return ok;
}
typedef struct { void *queue,*context;void (*callback)(void *);unsigned char internal[32]; } Async;
typedef HRESULT (*Init)(void *);
typedef HRESULT (*Add)(void *,unsigned,void *);
typedef HRESULT (*Result)(void *);
typedef HRESULT (*Folder)(void *,size_t,char *,size_t *);
typedef HRESULT (*FolderSize)(void *,uint64_t *);
typedef HRESULT (*Quota)(void *,int64_t *);
static volatile LONG calls;
static void complete(void *unused) { (void)unused;InterlockedIncrement(&calls); }
static HRESULT await(Async *async,Result result)
{
    ULONGLONG until=GetTickCount64()+30000;HRESULT hr;
    do { hr=result(async);if(hr!=(HRESULT)0x8000000a)break;Sleep(5); }while(GetTickCount64()<until);
    printf("ASYNC result=%08lx\n",(unsigned long)hr);return hr;
}
void entry(void)
{
    if(!fixture_private_root())ExitProcess(1);
    HMODULE dll=LoadLibraryW(L"PlayFabGameSave.dll");if(!dll) { printf("LOAD error=%lu\n",GetLastError());ExitProcess(1); }
    char forwarding[8];
    if(GetEnvironmentVariableA("FH6_PROFILE_FORWARD_TEST",forwarding,sizeof(forwarding))) {
        typedef HRESULT (*Ten)(uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t);
        Ten ten=(Ten)GetProcAddress(dll,"PFGameSaveFilesSetUiCallbacks");
        BOOL ok=ten && ten(1,2,3,4,5,6,7,8,9,10)==0x1234;
        puts(ok ? "PROFILE_XBOX_FORWARD_TEN_ARGUMENTS=PASS":"PROFILE_XBOX_FORWARD_TEN_ARGUMENTS=FAIL");ExitProcess(ok ? 0:1);
    }
    Init init=(Init)GetProcAddress(dll,"PFGameSaveFilesInitialize");
    Add add=(Add)GetProcAddress(dll,"PFGameSaveFilesAddUserWithUiAsync"),upload=(Add)GetProcAddress(dll,"PFGameSaveFilesUploadWithUiAsync");
    Folder folder=(Folder)GetProcAddress(dll,"PFGameSaveFilesGetFolder");
    Result add_result=(Result)GetProcAddress(dll,"PFGameSaveFilesAddUserWithUiResult"),upload_result=(Result)GetProcAddress(dll,"PFGameSaveFilesUploadWithUiResult");
    unsigned char args[256]={0};Async async={.callback=complete};void *user=(void *)0x1234;
    HRESULT hr=init(args);printf("INIT result=%08lx\n",(unsigned long)hr);BOOL ok=hr==S_OK;
    /* Match the game: the provider owns its private async runtime. The caller
     * must not repair initialization by invoking a private DLL entry point. */
    char options_text[4]={0};unsigned options=0;
    if(GetEnvironmentVariableA("FH6_PROFILE_ADD_OPTIONS",options_text,sizeof(options_text)))options=(unsigned)strtoul(options_text,NULL,10);
    if(ok) { hr=add(user,4,&async);ok=hr==E_INVALIDARG; }
    if(ok) { hr=add(user,options,&async);printf("ADD result=%08lx options=%u\n",(unsigned long)hr,options);ok=hr==S_OK && await(&async,add_result)==S_OK; }
    char root[1800];size_t required=0;
    if(ok)ok=folder(user,sizeof(root),root,&required)==S_OK && required==strlen(root)+1;
    if(ok) {
        unsigned char room[16],wrong[16];memset(room,0x11,sizeof(room));memset(wrong,0x22,sizeof(wrong));
        ok=private_profile_session(GetCurrentProcessId(),room) && !private_profile_session(GetCurrentProcessId(),wrong);
    }
    if(ok) {
        char path[2000];snprintf(path,sizeof(path),"%s\\User_profile",root);
        ok=CreateDirectoryA(path,NULL) || GetLastError()==ERROR_ALREADY_EXISTS;
        snprintf(path,sizeof(path),"%s\\User_profile\\C_ProfileData",root);
        HANDLE file=CreateFileA(path,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_ALWAYS,0,NULL);DWORD got=0;char value[64]={0};
        ok=ok && file!=INVALID_HANDLE_VALUE && ReadFile(file,value,sizeof(value),&got,NULL);
        static const char content[]="money=12 xp=34 garage=56\n";
        if(ok && got)ok=got==sizeof(content)-1 && !memcmp(value,content,sizeof(content)-1);
        if(ok && !got) { DWORD written;ok=WriteFile(file,content,sizeof(content)-1,&written,NULL) && written==sizeof(content)-1; }
        if(ok) {
            /* The game can query size/quota while its writer owns a file.
             * Measuring must not try to open/read an upload snapshot. */
            uint64_t size=0;int64_t remaining=0;
            HRESULT size_hr=((FolderSize)GetProcAddress(dll,"PFGameSaveFilesGetFolderSize"))(user,&size);
            HRESULT quota_hr=((Quota)GetProcAddress(dll,"PFGameSaveFilesGetRemainingQuota"))(user,&remaining);
            ok=size_hr==S_OK && quota_hr==S_OK && size==sizeof(content)-1 && size+remaining==64*1024*1024;
            printf("PROFILE_SIZE_QUOTA_WITH_OPEN_WRITER=%s size_result=%08lx quota_result=%08lx\n",ok ? "PASS":"FAIL",(unsigned long)size_hr,(unsigned long)quota_hr);
        }
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
    }
    char failure[8];BOOL expect_failure=GetEnvironmentVariableA("FH6_PROFILE_EXPECT_UPLOAD_FAILURE",failure,sizeof(failure))!=0;
    if(ok) { memset(&async,0,sizeof(async));async.callback=complete;hr=upload(user,0,&async);printf("UPLOAD result=%08lx\n",(unsigned long)hr);ok=hr==S_OK && await(&async,upload_result)==(expect_failure ? (HRESULT)0x89237005:S_OK); }
    ULONGLONG until=GetTickCount64()+3000;while(calls<2 && GetTickCount64()<until)Sleep(5);
    ok=ok && calls==2;
    printf("PROFILE_PROXY_DB_ROUNDTRIP_CALLBACKS=%s\n",ok ? "PASS":"FAIL");fflush(NULL);ExitProcess(ok ? 0:1);
}
