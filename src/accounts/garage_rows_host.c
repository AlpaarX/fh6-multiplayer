/* Dedicated bounded diagnostic host. No gameplay network,
 * keyboard/mouse, save APIs or arbitrary module/path inputs. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"
#include "accounts/garage_rows_shared.h"
#include "build/garage_rows_blob.h"
static BOOL load_rows(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+96>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-garage-rows-%ls.dll",temp,GARAGE_ROWS_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(garage_rows_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(garage_rows_blob) &&
            ReadFile(file,bytes,sizeof(garage_rows_blob),&got,NULL) && got==sizeof(garage_rows_blob) && !memcmp(bytes,garage_rows_blob,sizeof(garage_rows_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,garage_rows_blob,sizeof(garage_rows_blob),&got,NULL) && got==sizeof(garage_rows_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-garage-rows-",16)) {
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
        FARPROC enable=probe ? GetProcAddress(probe,"GarageRowsEnable"):NULL;
        uintptr_t target=enable ? resident+(uintptr_t)enable-(uintptr_t)probe:0;if(probe)FreeLibrary(probe);
        HANDLE thread=target ? CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)target,NULL,0,NULL):NULL;
        DWORD code=99;BOOL ok=thread && WaitForSingleObject(thread,5000)==WAIT_OBJECT_0 && GetExitCodeThread(thread,&code) && code==0;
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
    DWORD pid=target();if(!pid)ExitProcess(2);
    WCHAR name[96];swprintf(name,96,L"Local\\FH6GarageRowsHost-%lu",pid);
    HANDLE lock=CreateMutexW(NULL,TRUE,name);if(!lock || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
    swprintf(name,96,L"Local\\FH6GarageRows-%lu",pid);
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(GarageRowsShared),name);
    if(!mapping || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
    GarageRowsShared *shared=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared));if(!shared)ExitProcess(2);
    memset(shared,0,sizeof(*shared));shared->magic=GARAGE_ROWS_MAGIC;shared->bytes=sizeof(*shared);shared->heartbeat=GetTickCount64();
    HANDLE game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    BOOL loaded=game && load_rows(pid),alive=FALSE;ULONGLONG start=GetTickCount64();
    printf("GARAGE_ROWS loaded=%s maximum_seconds=%u mutations=no\n",loaded ? "yes":"no",GARAGE_ROWS_SECONDS);fflush(NULL);
    while(loaded && GetTickCount64()-start<(GARAGE_ROWS_SECONDS+3)*1000ULL) {
        DWORD code=STILL_ACTIVE;
        alive=GetExitCodeProcess(game,&code) && code==STILL_ACTIVE;
        if(!alive) { printf("GARAGE_ROWS game_exited=yes code=0x%08lx\n",code);break; }
        shared->heartbeat=GetTickCount64();
        LONG status=InterlockedCompareExchange((volatile LONG *)&shared->status,0,0);
        if(status==3 || status==4)break;
        Sleep(20);
    }
    shared->heartbeat=0;MemoryBarrier();GarageRowsResult r=shared->result;
    printf("GARAGE_ROWS status=%u error=%u total=%u records=%u excluded_types=%u matching3176=%u other=%u game_alive=%s\n",
        shared->status,shared->error,r.total,r.records,r.presentation,r.matching,r.other,alive ? "yes":"no");fflush(NULL);
    BOOL ok=loaded && alive && shared->status==3 && !shared->error;
    if(game)CloseHandle(game);UnmapViewOfFile(shared);CloseHandle(mapping);ReleaseMutex(lock);CloseHandle(lock);
    ExitProcess(ok ? 0:3);
}
