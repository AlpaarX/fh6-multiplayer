/* Read-only status of our purchase bridge. No injection, game memory access,
 * game input or UI mutation. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"
#include "accounts/purchase_shared.h"
static DWORD target(void)
{
    DWORD pid=0;HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot==INVALID_HANDLE_VALUE)return 0;
    PROCESSENTRY32W item={.dwSize=sizeof(item)};
    if(Process32FirstW(snapshot,&item))do {
        if(!lstrcmpiW(item.szExeFile,L"forzahorizon6.exe")) { if(pid) { pid=0;break; }pid=item.th32ProcessID; }
    }while(Process32NextW(snapshot,&item));
    CloseHandle(snapshot);if(!pid)return 0;
    snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return 0;
    MODULEENTRY32W module={.dwSize=sizeof(module)};BYTE digest[32];BOOL verified=FALSE;
    if(Module32FirstW(snapshot,&module))do {
        if(!lstrcmpiW(module.szModule,L"forzahorizon6.exe")) {
            verified=hash_file(module.szExePath,digest) && !memcmp(digest,expected_digest,32);break;
        }
    }while(Module32NextW(snapshot,&module));
    CloseHandle(snapshot);return verified ? pid:0;
}
void entry(void)
{
    DWORD pid=target();if(!pid) { puts("PURCHASE_STATUS game=unavailable");ExitProcess(2); }
    WCHAR name[96],lock[96];purchase_shared_names(pid,name,lock);
    HANDLE mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    if(!mapping) { puts("PURCHASE_STATUS game=alive bridge=absent cleanup=finished");fflush(NULL);ExitProcess(0); }
    HANDLE mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,lock);
    const PurchaseShared *view=MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(*view));
    if(!view || !mutex || WaitForSingleObject(mutex,1000)!=WAIT_OBJECT_0)ExitProcess(2);
    BOOL ok=view->magic==PURCHASE_SHARED_MAGIC && view->bytes==sizeof(*view);
    if(ok)printf("PURCHASE_STATUS game=alive bridge=present native_status=%u native_error=%u phase=%u error=%u producer_heartbeat=%s\n",
        view->native_status,view->native_error,view->phase,view->error,view->heartbeat ? "set":"cleared");
    ReleaseMutex(mutex);if(view)UnmapViewOfFile(view);CloseHandle(mapping);CloseHandle(mutex);fflush(NULL);ExitProcess(ok ? 0:2);
}
