#pragma once
#include <tlhelp32.h>
#include <wchar.h>
#include "accounts/purchase_shared.h"
#include "build/purchase_native_blob.h"
static struct {
    HANDLE mapping,mutex,owner;PurchaseShared *shared;DWORD pid;
    BOOL attempted,loaded;
    uint32_t reported_native,reported_native_error;
} purchase_host;
static BOOL purchase_host_load(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+96>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-purchase-native-%ls.dll",temp,PURCHASE_NATIVE_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(purchase_native_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(purchase_native_blob) &&
            ReadFile(file,bytes,sizeof(purchase_native_blob),&got,NULL) && got==sizeof(purchase_native_blob) && !memcmp(bytes,purchase_native_blob,sizeof(purchase_native_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,purchase_native_blob,sizeof(purchase_native_blob),&got,NULL) && got==sizeof(purchase_native_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-purchase-native-",20)) {
            if(!lstrcmpiW(item.szExePath,path))resident=(uintptr_t)item.modBaseAddr;
            else foreign=TRUE;
        }
        if(!lstrcmpiW(item.szModule,name) && (uintptr_t)loader-(uintptr_t)local<item.modBaseSize)
            remote_loader=(uintptr_t)item.modBaseAddr+(uintptr_t)loader-(uintptr_t)local;
    }while(Module32NextW(snapshot,&item));
    CloseHandle(snapshot);if(foreign || !remote_loader)return FALSE;
    HANDLE process=OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_WRITE|PROCESS_VM_READ,FALSE,pid);
    if(!process)return FALSE;
    if(resident) {
        HMODULE probe=LoadLibraryExW(path,NULL,DONT_RESOLVE_DLL_REFERENCES);
        FARPROC enable=probe ? GetProcAddress(probe,"PurchaseEnable"):NULL;
        uintptr_t target=enable ? resident+(uintptr_t)enable-(uintptr_t)probe:0;if(probe)FreeLibrary(probe);
        HANDLE thread=target ? CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)target,NULL,0,NULL):NULL;
        DWORD create_error=thread ? 0:GetLastError(),code=99;
        DWORD waited=thread ? WaitForSingleObject(thread,5000):WAIT_FAILED;
        BOOL got=thread && GetExitCodeThread(thread,&code);
        BOOL ok=thread && waited==WAIT_OBJECT_0 && got && code==0;
        printf("PURCHASE_RESUME target=%llx thread=%s create_error=%lu wait=%lu exit_read=%u exit=%lu\n",
            (unsigned long long)target,thread ? "yes":"no",create_error,waited,(unsigned)got,code);fflush(NULL);
        if(thread)CloseHandle(thread);CloseHandle(process);return ok;
    }
    SIZE_T size=(wcslen(path)+1)*sizeof(WCHAR),written=0;
    void *remote=VirtualAllocEx(process,NULL,size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    BOOL ok=remote && WriteProcessMemory(process,remote,path,size,&written) && written==size;
    HANDLE thread=ok ? CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)remote_loader,remote,0,NULL):NULL;
    BOOL finished=thread && WaitForSingleObject(thread,5000)==WAIT_OBJECT_0;DWORD code=0;
    ok=finished && GetExitCodeThread(thread,&code) && code!=0;
    if(remote && (!thread || finished))VirtualFreeEx(process,remote,0,MEM_RELEASE);
    if(thread)CloseHandle(thread);CloseHandle(process);return ok;
}
static BOOL purchase_host_retire_wait(DWORD timeout)
{
    if(!purchase_host.shared)return TRUE;
    DWORD lock=WaitForSingleObject(purchase_host.mutex,timeout);
    if(lock!=WAIT_OBJECT_0 && lock!=WAIT_ABANDONED)return FALSE;
    purchase_host.shared->enabled=0;purchase_host.shared->heartbeat=0;
    ReleaseMutex(purchase_host.mutex);return TRUE;
}
static BOOL purchase_host_retire(void) { return purchase_host_retire_wait(0); }
static void purchase_host_close(void)
{
    purchase_host_retire_wait(1000);
    BOOL restored=!purchase_host.loaded;ULONGLONG start=GetTickCount64();
    while(purchase_host.loaded && GetTickCount64()-start<5000) {
        if(WaitForSingleObject(purchase_host.mutex,10)==WAIT_OBJECT_0) {
            restored=purchase_host.shared->native_status==3 && !purchase_host.shared->native_error;
            ReleaseMutex(purchase_host.mutex);if(restored)break;
        }
        Sleep(20);
    }
    if(purchase_host.loaded) { printf("PURCHASE_UI restored=%s\n",restored ? "yes":"pending");fflush(NULL); }
    if(purchase_host.shared)UnmapViewOfFile(purchase_host.shared);
    if(purchase_host.mapping)CloseHandle(purchase_host.mapping);
    if(purchase_host.mutex)CloseHandle(purchase_host.mutex);
    if(purchase_host.owner) { ReleaseMutex(purchase_host.owner);CloseHandle(purchase_host.owner); }
    memset(&purchase_host,0,sizeof(purchase_host));
}
static BOOL purchase_host_start(DWORD pid,const AccountView *account)
{
    WCHAR name[96],lock[96],owner[96];purchase_shared_names(pid,name,lock);
    swprintf(owner,96,L"Local\\FH6MP.Purchase.Producer.1.%lu",pid);
    purchase_host.owner=CreateMutexW(NULL,TRUE,owner);
    if(!purchase_host.owner)return FALSE;
    if(GetLastError()==ERROR_ALREADY_EXISTS) { CloseHandle(purchase_host.owner);purchase_host.owner=NULL;return FALSE; }
    purchase_host.mutex=CreateMutexW(NULL,FALSE,lock);
    purchase_host.mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(PurchaseShared),name);
    BOOL existing=GetLastError()==ERROR_ALREADY_EXISTS;
    if(!purchase_host.mapping || !purchase_host.mutex)return FALSE;
    purchase_host.shared=MapViewOfFile(purchase_host.mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(PurchaseShared));
    if(!purchase_host.shared || WaitForSingleObject(purchase_host.mutex,1000)!=WAIT_OBJECT_0)return FALSE;
    BOOL ready=!existing || (purchase_host.shared->magic==PURCHASE_SHARED_MAGIC && purchase_host.shared->bytes==sizeof(PurchaseShared) &&
                            !purchase_host.shared->heartbeat && purchase_host.shared->native_status==3);
    if(ready) {
        memset(purchase_host.shared,0,sizeof(PurchaseShared));
        purchase_host.shared->magic=PURCHASE_SHARED_MAGIC;purchase_host.shared->bytes=sizeof(PurchaseShared);
        purchase_host.shared->producer=GetCurrentProcessId();purchase_host.shared->heartbeat=GetTickCount64();
        purchase_host.shared->account=*account;purchase_host.shared->enabled=1;
        purchase_host.shared->native_status=1;
    }
    ReleaseMutex(purchase_host.mutex);if(!ready)return FALSE;
    purchase_host.loaded=purchase_host_load(pid);return purchase_host.loaded;
}
static BOOL purchase_host_poll(DWORD pid,const AccountView *account,BOOL supported,PurchaseNativeInput *out)
{
    memset(out,0,sizeof(*out));
    char gate[4]={0};
    if(GetEnvironmentVariableA("FH6MP_PURCHASE_UI",gate,sizeof(gate))!=1 || gate[0]!='1')return FALSE;
    if(!purchase_host.attempted) {
        if(!supported || !account->active)return FALSE;
        purchase_host.pid=pid;purchase_host.attempted=TRUE;
        BOOL ok=purchase_host_start(pid,account);
        purchase_host.reported_native=UINT32_MAX;
        printf("PURCHASE_UI loader=%s\n",ok ? "ready":"FAILED");fflush(NULL);
        if(!ok) { purchase_host_close();purchase_host.attempted=TRUE;purchase_host.pid=pid;return FALSE; }
    }
    if(purchase_host.pid!=pid || !purchase_host.loaded || WaitForSingleObject(purchase_host.mutex,0)!=WAIT_OBJECT_0)return FALSE;
    purchase_host.shared->account=*account;purchase_host.shared->enabled=supported && account->active;
    purchase_host.shared->heartbeat=GetTickCount64();*out=purchase_host.shared->native;
    if(purchase_host.reported_native!=purchase_host.shared->native_status ||
       purchase_host.reported_native_error!=purchase_host.shared->native_error) {
        printf("PURCHASE_UI status=%u error=%u model=%u\n",purchase_host.shared->native_status,
            purchase_host.shared->native_error,out->model);fflush(NULL);
        purchase_host.reported_native=purchase_host.shared->native_status;
        purchase_host.reported_native_error=purchase_host.shared->native_error;
    }
    ReleaseMutex(purchase_host.mutex);return TRUE;
}
static void purchase_host_publish(const PurchaseQuote *quote,const PurchaseIntent *intent,uint32_t phase,uint32_t error,
                                  uint64_t acknowledged_submit,unsigned paint_supported)
{
    if(!purchase_host.shared || WaitForSingleObject(purchase_host.mutex,0)!=WAIT_OBJECT_0)return;
    purchase_host.shared->quote=*quote;purchase_host.shared->intent=*intent;
    purchase_host.shared->phase=phase;purchase_host.shared->error=error;
    purchase_host.shared->acknowledged_submit=acknowledged_submit;
    purchase_host.shared->paint_supported=!!paint_supported;
    ReleaseMutex(purchase_host.mutex);
}
