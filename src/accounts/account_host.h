#pragma once
#include <tlhelp32.h>
#include "accounts/account_shared.h"
#include "build/account_native_blob.h"
static struct { HANDLE mapping,mutex;AccountShared *view;DWORD pid;BOOL attempted; } account_host;
static BOOL account_host_load(DWORD pid)
{
    WCHAR directory[MAX_PATH],path[MAX_PATH];DWORD n=GetTempPathW(MAX_PATH,directory);
    if(!n || n+90>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-account-%ls.dll",directory,ACCOUNT_NATIVE_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD bytes=GetFileSize(file,NULL),got=0;unsigned char *copy=HeapAlloc(GetProcessHeap(),0,sizeof(account_native_blob));
        BOOL match=copy && bytes==sizeof(account_native_blob) && ReadFile(file,copy,bytes,&got,NULL) && got==bytes && !memcmp(copy,account_native_blob,bytes);
        if(copy)HeapFree(GetProcessHeap(),0,copy);CloseHandle(file);if(!match)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD written=0;BOOL ok=WriteFile(file,account_native_blob,sizeof(account_native_blob),&written,NULL) && written==sizeof(account_native_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    HMODULE local=NULL;FARPROC load=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");
    if(!load || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)load,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *basename=wcsrchr(local_path,L'\\');basename=basename ? basename+1:local_path;
    ULONG_PTR remote_load=0,resident=0;BOOL foreign=FALSE;
    HANDLE modules=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(modules==INVALID_HANDLE_VALUE)return FALSE;
    MODULEENTRY32W module={.dwSize=sizeof(module)};
    if(Module32FirstW(modules,&module))do {
        if(!wcsncmp(module.szModule,L"fh6-account-",12)) {
            if(!lstrcmpiW(module.szExePath,path))resident=(ULONG_PTR)module.modBaseAddr;
            else if(lstrcmpiW(module.szModule,L"fh6-account-12ea847e2aeef6634cb98dffe1caaf6fa0528d1afc43ddaeb11af71ddc3f6455.dll") &&
                    lstrcmpiW(module.szModule,L"fh6-account-6ecb62952436f17d4be8c5216498ebaed05eb90f708b3cd2688bb5714f54ada3.dll") &&
                    lstrcmpiW(module.szModule,L"fh6-account-fe62c4fc3c61aab64f98a5bba049e39e490f23bffe4a7bf60c203df8f4f8f0b9.dll") &&
                    lstrcmpiW(module.szModule,L"fh6-account-44726d3a78d4655379d55e81a8758e6894ebb23edf487075a7f6977d5cecdb07.dll") &&
                    lstrcmpiW(module.szModule,L"fh6-account-3a95ee09ea89af23f2056ad78ba6d8410a269cadcee6d151b73e1e7b8c512f75.dll"))foreign=TRUE;
            /* This exact diagnostic failed before installing any hook because
             * its guard rejected PAGE_WRITECOPY. Private trial evidence and
             * fixed metadata post-check verify all original slots intact.
             * Its worker returned; keep the inert image resident. The second
             * exact predecessors completed cleanup trials with original getter
             * metadata restored. Their UI-context workers also returned.
             * Exact44726d3 predecessor cooperatively disconnected before the
             * garage preview: all four original descriptors and converter
             * matched in server-garage-preview-header-retirement-20261106.
             * Exact3a95ee09 was also retired after the first garage filter
             * trial: garage-filter-live-20261106/first-header-cleanup.json. */
        }
        if(!lstrcmpiW(module.szModule,basename) && (ULONG_PTR)load-(ULONG_PTR)local<module.modBaseSize)
            remote_load=(ULONG_PTR)module.modBaseAddr+(ULONG_PTR)load-(ULONG_PTR)local;
    } while(Module32NextW(modules,&module));
    CloseHandle(modules);if(foreign)return FALSE;if(!remote_load)return FALSE;
    HANDLE process=OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_WRITE|PROCESS_VM_READ,FALSE,pid);
    if(!process)return FALSE;
    if(resident) {
        HMODULE dll=LoadLibraryExW(path,NULL,DONT_RESOLVE_DLL_REFERENCES);
        FARPROC enable=dll ? GetProcAddress(dll,"AccountBridgeEnable"):NULL;
        ULONG_PTR address=enable ? resident+(ULONG_PTR)enable-(ULONG_PTR)dll:0;if(dll)FreeLibrary(dll);
        HANDLE thread=address ? CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)address,NULL,0,NULL):NULL;DWORD result=99;
        DWORD create_error=thread ? 0:GetLastError(),waited=thread ? WaitForSingleObject(thread,5000):WAIT_FAILED;
        BOOL got=thread && GetExitCodeThread(thread,&result);
        BOOL ok=thread && waited==WAIT_OBJECT_0 && got && !result;
        printf("ACCOUNT_RESUME target=%llx thread=%s create_error=%lu wait=%lu exit_read=%u exit=%lu\n",
            (unsigned long long)address,thread ? "yes":"no",create_error,waited,(unsigned)got,result);fflush(NULL);
        if(thread)CloseHandle(thread);CloseHandle(process);return ok;
    }
    SIZE_T bytes=(wcslen(path)+1)*sizeof(WCHAR),written=0;
    void *remote=VirtualAllocEx(process,NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    BOOL ok=remote && WriteProcessMemory(process,remote,path,bytes,&written) && written==bytes;
    HANDLE thread=ok ? CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)remote_load,remote,0,NULL):NULL;
    BOOL finished=thread && WaitForSingleObject(thread,5000)==WAIT_OBJECT_0;DWORD result=0;
    ok=finished && GetExitCodeThread(thread,&result) && result;
    if(remote && (!thread || finished))VirtualFreeEx(process,remote,0,MEM_RELEASE);
    if(thread)CloseHandle(thread);CloseHandle(process);return ok;
}
static BOOL account_host_retire_wait(DWORD milliseconds)
{
    if(!account_host.view)return TRUE;
    DWORD locked=WaitForSingleObject(account_host.mutex,milliseconds);
    if(locked!=WAIT_OBJECT_0 && locked!=WAIT_ABANDONED)return FALSE;
    account_host.view->heartbeat=0;account_view_leave(&account_host.view->view);
    ReleaseMutex(account_host.mutex);return TRUE;
}
/* Revoke presentation at shutdown entry without waiting for other cleanup.
 * A busy producer mutex leaves all handles intact; close retries below. */
static BOOL account_host_retire(void) { return account_host_retire_wait(0); }
static void account_host_close(void)
{
    account_host_retire_wait(1000);
    if(account_host.view)UnmapViewOfFile(account_host.view);
    if(account_host.mapping)CloseHandle(account_host.mapping);if(account_host.mutex)CloseHandle(account_host.mutex);
    memset(&account_host,0,sizeof(account_host));
}
static BOOL account_host_start(DWORD pid)
{
    WCHAR mapping[80],mutex[80];account_shared_names(pid,mapping,mutex);
    account_host.attempted=TRUE;account_host.pid=pid;
    account_host.mutex=CreateMutexW(NULL,FALSE,mutex);
    account_host.mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(AccountShared),mapping);
    if(!account_host.mutex || !account_host.mapping)return FALSE;
    account_host.view=MapViewOfFile(account_host.mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(AccountShared));
    if(!account_host.view || WaitForSingleObject(account_host.mutex,1000)!=WAIT_OBJECT_0)return FALSE;
    memset(account_host.view,0,sizeof(AccountShared));account_host.view->magic=ACCOUNT_SHARED_MAGIC;
    account_host.view->bytes=sizeof(AccountShared);account_host.view->producer=GetCurrentProcessId();
    account_host.view->heartbeat=GetTickCount64();ReleaseMutex(account_host.mutex);
    return account_host_load(pid);
}
static void account_host_publish(DWORD pid,const AccountView *view)
{
    if(!account_host.attempted) {
        /* Explicit diagnostic gate until native ABI/lifetime fixtures and a
         * live pause-header trial pass. Ordinary multiplayer stays unchanged. */
        char enabled[4]={0};if(GetEnvironmentVariableA("FH6MP_ACCOUNT_UI",enabled,sizeof(enabled))!=1 || enabled[0]!='1')return;
        BOOL ok=account_host_start(pid);printf("ACCOUNT_UI loader=%s\n",ok ? "ready":"FAILED");fflush(NULL);
        if(!ok)return;
    }
    if(account_host.pid!=pid || !account_host.view || WaitForSingleObject(account_host.mutex,0)!=WAIT_OBJECT_0)return;
    account_host.view->view=*view;account_host.view->heartbeat=GetTickCount64();ReleaseMutex(account_host.mutex);
}
