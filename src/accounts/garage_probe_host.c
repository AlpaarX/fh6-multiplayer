/* Dedicated bounded diagnostic host. No gameplay network, native object calls,
 * keyboard/mouse, save APIs or arbitrary module/path inputs. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"
#include "accounts/garage_probe_shared.h"
#include "build/garage_probe_blob.h"
static BOOL load_probe(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+96>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-garage-probe-%ls.dll",temp,GARAGE_PROBE_SHA);
    WCHAR retired_path[MAX_PATH];swprintf(retired_path,MAX_PATH,L"%lsfh6-garage-probe-af3c181d2cb77f2d97bad3e370521d31001235668e14e6f7b783c920ff49fad1.dll",temp);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(garage_probe_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(garage_probe_blob) &&
            ReadFile(file,bytes,sizeof(garage_probe_blob),&got,NULL) && got==sizeof(garage_probe_blob) && !memcmp(bytes,garage_probe_blob,sizeof(garage_probe_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,garage_probe_blob,sizeof(garage_probe_blob),&got,NULL) && got==sizeof(garage_probe_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-garage-probe-",17)) {
            if(!lstrcmpiW(item.szExePath,path))resident=(uintptr_t)item.modBaseAddr;
            /* Exact predecessor completed its bounded trial and restored all
             * three original slots; keep its inert code resident. */
            else if(lstrcmpiW(item.szExePath,retired_path))foreign=TRUE;
        }
        if(!lstrcmpiW(item.szModule,name) && (uintptr_t)loader-(uintptr_t)local<item.modBaseSize)
            remote_loader=(uintptr_t)item.modBaseAddr+(uintptr_t)loader-(uintptr_t)local;
    }while(Module32NextW(snapshot,&item));
    CloseHandle(snapshot);if(foreign || !remote_loader)return FALSE;
    HANDLE process=OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_WRITE|PROCESS_VM_READ,FALSE,pid);
    if(!process)return FALSE;
    if(resident) {
        HMODULE probe=LoadLibraryExW(path,NULL,DONT_RESOLVE_DLL_REFERENCES);
        FARPROC enable=probe ? GetProcAddress(probe,"GarageProbeEnable"):NULL;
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
    WCHAR name[96];swprintf(name,96,L"Local\\FH6GarageProbeHost-%lu",pid);
    HANDLE lock=CreateMutexW(NULL,TRUE,name);if(!lock || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
    swprintf(name,96,L"Local\\FH6GarageProbe-%lu",pid);
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(GarageProbeShared),name);
    if(!mapping || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
    GarageProbeShared *shared=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared));if(!shared)ExitProcess(2);
    memset(shared,0,sizeof(*shared));shared->magic=GARAGE_PROBE_MAGIC;shared->bytes=sizeof(*shared);shared->heartbeat=GetTickCount64();
    HANDLE game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    BOOL loaded=game && load_probe(pid),failed=!loaded;ULONGLONG start=GetTickCount64(),reported=0;
    printf("GARAGE_PROBE loaded=%s seconds=%u native_values=no\n",loaded ? "yes":"no",GARAGE_PROBE_SECONDS);fflush(NULL);
    while(loaded && GetTickCount64()-start<(GARAGE_PROBE_SECONDS+3)*1000ULL) {
        DWORD code=STILL_ACTIVE;
        if(!GetExitCodeProcess(game,&code) || code!=STILL_ACTIVE) {
            printf("GARAGE_PROBE game_exited=yes windows_exit_code=0x%08lx\n",code);failed=TRUE;break;
        }
        shared->heartbeat=GetTickCount64();
        if(GetTickCount64()-reported>=5000 || shared->status==3 || shared->error) {
            printf("GARAGE_PROBE status=%u error=%u collection_reads=%llu groups_reads=%llu selected_reads=%llu\n",
                shared->status,shared->error,shared->rows[0].reads,shared->rows[1].reads,shared->rows[2].reads);fflush(NULL);reported=GetTickCount64();
        }
        if(shared->status==3 || shared->error ||
           (shared->rows[0].reads && shared->rows[1].reads && shared->rows[2].reads))break;
        Sleep(50);
    }
    shared->heartbeat=0;
    for(unsigned i=0;loaded && shared->status==2 && i<60;i++)Sleep(50);
    BOOL restored=shared->status==3;
    for(unsigned i=0;i<3;i++) {
        GarageProbeRow row=shared->rows[i];
        printf("GARAGE_CALLS slot=%u raw=%llu owner=%llu missing=%llu rejected=%llu\n",i,
            shared->stats[i].raw,shared->stats[i].owner,shared->stats[i].missing,shared->stats[i].rejected);
        printf("GARAGE_TYPE slot=%u reads=%llu page_rva=0x%llx collection_rva=0x%llx methods=",i,row.reads,row.page_type,row.collection_type);
        for(unsigned j=0;j<GARAGE_PROBE_METHODS;j++)printf("%s%llx",j ? ",":"",row.methods[j]);puts("");
    }
    BOOL exercised=shared->rows[0].reads && shared->rows[1].reads && shared->rows[2].reads;
    printf("GARAGE_PROBE restored=%s exercised=%s\n",restored ? "yes":"no",exercised ? "yes":"no");fflush(NULL);
    if(game)CloseHandle(game);UnmapViewOfFile(shared);CloseHandle(mapping);ReleaseMutex(lock);CloseHandle(lock);
    ExitProcess(failed || !restored ? 3:exercised ? 0:4);
}
