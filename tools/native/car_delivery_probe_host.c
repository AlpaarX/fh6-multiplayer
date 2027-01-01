/* FAILED INLINE PROTOTYPE: PID530200 exited after arming before any call.
 * Cause uncertain; do not retry. Building does not inject. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"
#include "car_delivery_probe.h"
#include "build/car_delivery_probe_blob.h"
static BOOL load_probe(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+96>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-delivery-probe-%ls.dll",temp,DELIVERY_PROBE_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(delivery_probe_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(delivery_probe_blob) &&
            ReadFile(file,bytes,sizeof(delivery_probe_blob),&got,NULL) && got==sizeof(delivery_probe_blob) && !memcmp(bytes,delivery_probe_blob,sizeof(delivery_probe_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,delivery_probe_blob,sizeof(delivery_probe_blob),&got,NULL) && got==sizeof(delivery_probe_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-delivery-probe-",19)) {
            if(!lstrcmpiW(item.szExePath,path))resident=(uintptr_t)item.modBaseAddr;
            else foreign=TRUE;
        }
        if(!lstrcmpiW(item.szModule,name) && (uintptr_t)loader-(uintptr_t)local<item.modBaseSize)
            remote_loader=(uintptr_t)item.modBaseAddr+(uintptr_t)loader-(uintptr_t)local;
    }while(Module32NextW(snapshot,&item));
    CloseHandle(snapshot);if(foreign || !remote_loader)return FALSE;
    HANDLE process=OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_WRITE|PROCESS_VM_READ,FALSE,pid);
    if(!process)return FALSE;
    if(resident) { CloseHandle(process);return FALSE; }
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
    WCHAR name[96];swprintf(name,96,L"Local\\FH6DeliveryProbe-%lu",pid);
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(DeliveryProbeShared),name);
    if(!mapping || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
    DeliveryProbeShared *s=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*s));if(!s)ExitProcess(2);
    memset(s,0,sizeof(*s));s->magic=DELIVERY_PROBE_MAGIC;s->bytes=sizeof(*s);s->heartbeat=GetTickCount64();
    HANDLE game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    BOOL loaded=game && load_probe(pid);ULONGLONG started=GetTickCount64();uint32_t last_status=0;
    printf("DELIVERY_PROBE loaded=%u windows_pid=%lu observation_only=yes model_override=no\n",loaded,pid);fflush(NULL);
    while(loaded && GetTickCount64()-started<(DELIVERY_PROBE_SECONDS+12)*1000ULL && s->status!=3 && s->status!=4) {
        if(WaitForSingleObject(game,0)!=WAIT_TIMEOUT) { DWORD exit_code=0;BOOL got=GetExitCodeProcess(game,&exit_code);printf("DELIVERY_PROBE game_exited=yes exit_code_available=%u windows_exit_code=0x%08lx\n",got,exit_code);fflush(NULL);break; }
        s->heartbeat=GetTickCount64();if(s->status!=last_status) { last_status=s->status;printf("DELIVERY_PROBE progress_status=%u\n",last_status);fflush(NULL); }Sleep(50);
    }
    s->heartbeat=0;
    printf("DELIVERY_PROBE status=%u error=%u raw=%llu caller=0x%llx tid=%u owner_tid=%u inflight=%u\n",
        s->status,s->error,s->raw_calls,s->caller_rva,s->thread_id,s->owner_thread,s->inflight);
    printf("DELIVERY_INPUT manager=0x%llx manager_vt=0x%llx params=0x%llx out=0x%llx label=0x%llx mode=%u group=%u model=%u type=%u model_after=%u type_after=%u reads=0x%x\n",
        s->manager,s->manager_vt_rva,s->parameters,s->out_address,s->label_address,s->mode,s->group,s->model_before,s->type_before,s->model_after,s->type_after,s->read_mask);
    printf("DELIVERY_OUTPUT returned=0x%llx out_request=0x%llx request_vt=0x%llx copied_params=0x%llx copied_model=%u copied_type=%u return_matches_out=%u\n",
        s->returned,s->out_request,s->request_vt_rva,s->copied_parameters,s->copied_model,s->copied_type,s->return_matches_out);
    BOOL ok=loaded && s->status==3 && !s->error && s->caller_rva==0x4745477 && s->read_mask==511 && s->return_matches_out;
    printf("DELIVERY_PROBE restored=%u captured=%u result=%s\n",s->status==3,s->caller_rva==0x4745477,ok ? "PASS":"INCOMPLETE");fflush(NULL);
    if(game)CloseHandle(game);UnmapViewOfFile(s);CloseHandle(mapping);ExitProcess(ok ? 0:3);
}
