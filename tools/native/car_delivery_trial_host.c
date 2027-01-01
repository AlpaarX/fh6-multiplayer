/* Explicit private-instance observer host; no executable-code hooks. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"
#include "car_delivery_trial.h"
#include "car_delivery_trial_legacy.h"
#include "car_cache_observer.h"
#include <shellapi.h>
#include "car_cache_observer_legacy.h"
#include "build/car_delivery_trial_blob.h"
static BOOL legacy_retired(DWORD pid)
{
    WCHAR name[96];swprintf(name,96,L"Local\\FH6CarCacheObserver-%lu",pid);
    HANDLE h=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    const CacheObserverLegacyShared *v=h ? MapViewOfFile(h,FILE_MAP_READ,0,0,sizeof(*v)):NULL;
    BOOL ok=v && v->magic==CACHE_OBSERVER_LEGACY_MAGIC && v->bytes==sizeof(*v) &&
        v->status==3 && !v->error && v->restored==1 && v->component_released==1 && v->inflight==0;
    if(ok) {
        HANDLE process=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        MODULEENTRY32W m={.dwSize=sizeof(m)};HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);uintptr_t base=0,vt=0;
        if(snap!=INVALID_HANDLE_VALUE && Module32FirstW(snap,&m))do { if(!lstrcmpiW(m.szModule,L"forzahorizon6.exe"))base=(uintptr_t)m.modBaseAddr; }while(Module32NextW(snap,&m));
        ok=process && base && read_exact(process,(uintptr_t)v->module,&vt,8) && vt==base+0x693C1B8;
        if(process)CloseHandle(process);if(snap!=INVALID_HANDLE_VALUE)CloseHandle(snap);
    }
    if(v)UnmapViewOfFile(v);if(h)CloseHandle(h);return ok;
}
static BOOL observer_v2_retired(DWORD pid)
{
    WCHAR name[96];swprintf(name,96,L"Local\\FH6CarCacheObserverV2-%lu",pid);
    HANDLE h=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    const CacheObserverShared *v=h ? MapViewOfFile(h,FILE_MAP_READ,0,0,sizeof(*v)):NULL;
    BOOL ok=v && v->magic==CACHE_OBSERVER_MAGIC && v->bytes==sizeof(*v) && v->status==3 && !v->error &&
        v->restored==1 && v->component_released==1 && v->inflight==0;
    if(ok) {
        HANDLE process=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        MODULEENTRY32W m={.dwSize=sizeof(m)};HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);uintptr_t base=0,vt=0;
        if(snap!=INVALID_HANDLE_VALUE && Module32FirstW(snap,&m))do { if(!lstrcmpiW(m.szModule,L"forzahorizon6.exe"))base=(uintptr_t)m.modBaseAddr; }while(Module32NextW(snap,&m));
        ok=process && base && read_exact(process,(uintptr_t)v->module,&vt,8) && vt==base+0x693C1B8;
        if(process)CloseHandle(process);if(snap!=INVALID_HANDLE_VALUE)CloseHandle(snap);
    }
    if(v)UnmapViewOfFile(v);if(h)CloseHandle(h);return ok;
}
static BOOL trial_v1_retired(DWORD pid)
{
    WCHAR name[96];swprintf(name,96,L"Local\\FH6CarDeliveryTrialV1-%lu",pid);
    HANDLE h=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    const DeliveryTrialLegacyShared *v=h ? MapViewOfFile(h,FILE_MAP_READ,0,0,sizeof(*v)):NULL;
    BOOL ok=v && v->magic==DELIVERY_TRIAL_LEGACY_MAGIC && v->bytes==sizeof(*v) && v->status==3 && !v->error &&
        v->restored==1 && v->component_released==1 && v->inflight==0 && !v->swapped && !v->old_freed && v->prepare_error==42 && v->source_unchanged && v->nonmodel_preserved;
    if(ok) {
        HANDLE process=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        MODULEENTRY32W m={.dwSize=sizeof(m)};HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);uintptr_t base=0,vt=0;
        if(snap!=INVALID_HANDLE_VALUE && Module32FirstW(snap,&m))do { if(!lstrcmpiW(m.szModule,L"forzahorizon6.exe"))base=(uintptr_t)m.modBaseAddr; }while(Module32NextW(snap,&m));
        ok=process && base && read_exact(process,(uintptr_t)v->module,&vt,8) && vt==base+0x693C1B8;
        if(process)CloseHandle(process);if(snap!=INVALID_HANDLE_VALUE)CloseHandle(snap);
    }
    if(v)UnmapViewOfFile(v);if(h)CloseHandle(h);return ok;
}
static BOOL load_probe(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+96>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-car-delivery-trial-%ls.dll",temp,DELIVERY_TRIAL_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(delivery_trial_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(delivery_trial_blob) &&
            ReadFile(file,bytes,sizeof(delivery_trial_blob),&got,NULL) && got==sizeof(delivery_trial_blob) && !memcmp(bytes,delivery_trial_blob,sizeof(delivery_trial_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,delivery_trial_blob,sizeof(delivery_trial_blob),&got,NULL) && got==sizeof(delivery_trial_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-car-delivery-trial-",23)) {
            if(!lstrcmpiW(item.szExePath,path))resident=(uintptr_t)item.modBaseAddr;
            else if(!lstrcmpiW(item.szModule,L"fh6-car-delivery-trial-99fd2aed96d2545c9022b98ef9cf34cff80f03d8a58c3173cc3f75f407cb6f39.dll")) {
                static const BYTE known[32]={0x99,0xfd,0x2a,0xed,0x96,0xd2,0x54,0x5c,0x90,0x22,0xb9,0x8e,0xf9,0xcf,0x34,0xcf,0xf8,0x0f,0x03,0xd8,0xa5,0x8c,0x31,0x73,0xcc,0x3f,0x75,0xf4,0x07,0xcb,0x6f,0x39};
                BYTE digest[32];if(!hash_file(item.szExePath,digest) || memcmp(digest,known,32) || !trial_v1_retired(pid))foreign=TRUE;
            } else foreign=TRUE;
        } else if(!wcsncmp(item.szModule,L"fh6-car-cache-observer-",23)) {
            BYTE digest[32];
            if(!lstrcmpiW(item.szModule,L"fh6-car-cache-observer-78d988f82904a27c4bf6d79aa9034c5774a4bbaed9573e4673f6a45bf8d1ae85.dll")) {
                static const BYTE known[32]={0x78,0xd9,0x88,0xf8,0x29,0x04,0xa2,0x7c,0x4b,0xf6,0xd7,0x9a,0xa9,0x03,0x4c,0x57,0x74,0xa4,0xbb,0xae,0xd9,0x57,0x3e,0x46,0x73,0xf6,0xa4,0x5b,0xf8,0xd1,0xae,0x85};
                if(!hash_file(item.szExePath,digest) || memcmp(digest,known,32) || !legacy_retired(pid))foreign=TRUE;
            } else if(!lstrcmpiW(item.szModule,L"fh6-car-cache-observer-dbfa391889dfb310b350efb2d727d2196497b88ba1e6f6300c0ce66faa2cd42f.dll")) {
                static const BYTE known[32]={0xdb,0xfa,0x39,0x18,0x89,0xdf,0xb3,0x10,0xb3,0x50,0xef,0xb2,0xd7,0x27,0xd2,0x19,0x64,0x97,0xb8,0x8b,0xa1,0xe6,0xf6,0x30,0x0c,0x0c,0xe6,0x6f,0xaa,0x2c,0xd4,0x2f};
                if(!hash_file(item.szExePath,digest) || memcmp(digest,known,32) || !observer_v2_retired(pid))foreign=TRUE;
            } else foreign=TRUE;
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
static void stamp(const char *event,uint64_t utc,uint64_t ticks,uint64_t started)
{
    SYSTEMTIME t={0};
    if(utc) { FILETIME f={(DWORD)utc,(DWORD)(utc>>32)};FileTimeToSystemTime(&f,&t); }else GetSystemTime(&t);
    printf("CACHE_TIME event=%s utc=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ tick_ms=%llu elapsed_ms=%llu\n",event,t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,ticks,ticks-started);fflush(NULL);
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
    int argc=0;WCHAR **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    BOOL allowed=argv && argc==5 && !lstrcmpW(argv[1],L"--expected-source") && !lstrcmpW(argv[2],L"4147") &&
        !lstrcmpW(argv[3],L"--target") && !lstrcmpW(argv[4],L"342");
    if(argv)LocalFree(argv);if(!allowed)ExitProcess(2);
    DWORD pid=target();if(!pid)ExitProcess(2);
    WCHAR name[96];swprintf(name,96,L"Local\\FH6CarDeliveryTrialHost-%lu",pid);
    HANDLE host_lock=CreateMutexW(NULL,TRUE,name);if(!host_lock || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
    swprintf(name,96,L"Local\\FH6CarDeliveryTrialV2-%lu",pid);
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(DeliveryTrialShared),name);
    if(!mapping || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
    DeliveryTrialShared *s=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*s));if(!s)ExitProcess(2);
    memset(s,0,sizeof(*s));s->magic=DELIVERY_TRIAL_MAGIC;s->bytes=sizeof(*s);s->heartbeat=GetTickCount64();s->expected_source=4147;s->target=342;
    HANDLE game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    ULONGLONG started=GetTickCount64();stamp("host_start",0,started,started);
    BOOL loaded=game && load_probe(pid);uint32_t last_status=0;ULONGLONG reported=started;
    printf("CAR_DELIVERY_TRIAL loaded=%u windows_pid=%lu expected_source=4147 target=342 one_shot=yes code_writes=no\n",loaded,pid);fflush(NULL);
    while(loaded && GetTickCount64()-started<(DELIVERY_TRIAL_SECONDS+15)*1000ULL && s->status!=3 && s->status!=4) {
        if(WaitForSingleObject(game,0)!=WAIT_TIMEOUT) { DWORD code=0;BOOL got=GetExitCodeProcess(game,&code);printf("CAR_DELIVERY_TRIAL game_exited=yes exit_code_available=%u windows_exit_code=0x%08lx\n",got,code);fflush(NULL);break; }
        s->heartbeat=GetTickCount64();
        if(s->status!=last_status || GetTickCount64()-reported>=5000) {
            last_status=s->status;reported=GetTickCount64();
            printf("CAR_DELIVERY_TRIAL progress_status=%u updates=%llu module_matches=%llu mismatches=%llu pending=%llu typed=%llu pending0=%llu\n",last_status,s->updates,s->module_matches,s->module_mismatches,s->pending_entries,s->pending_typed,s->pending_status0);
            stamp("progress",0,reported,started);
        }
        Sleep(50);
    }
    s->heartbeat=0;stamp("host_end",0,GetTickCount64(),started);
    if(s->installed_utc)stamp("installed",s->installed_utc,s->installed_ms,started);
    if(s->captured_utc)stamp("captured",s->captured_utc,s->captured_ms,started);
    if(s->restored_utc)stamp("restored",s->restored_utc,s->restored_ms,started);
    printf("CACHE_FILTERS module_matches=%llu mismatches=%llu current_module=0x%llx pending=%llu typed=%llu pending0=%llu bad_vt=%llu status=%llu mode=%llu group=%llu type=%llu last_request=0x%llx last_params=0x%llx last_model=%u last_type=%u last_mode=%u last_group=%u last_status=%u\n",s->module_matches,s->module_mismatches,s->current_module,s->pending_entries,s->pending_typed,s->pending_status0,s->excluded_vt,s->excluded_status,s->excluded_mode,s->excluded_group,s->excluded_type,s->last_pending_request,s->last_pending_parameters,s->last_pending_model,s->last_pending_type,s->last_pending_mode,s->last_pending_group,s->last_pending_status);
    printf("CAR_DELIVERY_TRIAL status=%u error=%u updates=%llu owner_updates=%llu wrong_thread=%llu tid=%u expected_tid=%u install_tid=%u restore_tid=%u\n",
        s->status,s->error,s->updates,s->owner_updates,s->wrong_thread,s->update_thread,s->expected_owner,s->install_thread,s->restore_thread);
    printf("CACHE_RECEIVER module=0x%llx module_vt=0x%llx component=%u control=0x%llx private_table_retained=%u\n",
        s->module,s->module_vt_rva,s->component_index,s->control_block,s->private_table_retained);
    printf("CACHE_PENDING request=0x%llx request_vt=0x%llx params=0x%llx group_offset=0x%x mode=%u group=%u model=%u type=%u status_before=%u status_after=%u model_after=%u type_after=%u reads=0x%x dt_bits=0x%x\n",
        s->request,s->request_vt_rva,s->parameters,s->group_offset,s->mode,s->group,s->model,s->request_type,s->status_before,s->status_after,s->model_after,s->type_after,s->reads,s->dt_bits);
    printf("DELIVERY_REPLACEMENT expected=%u target=%u prepare_error=%u original=0x%llx second_copy=0x%llx source_unchanged=%u nonmodel_preserved=%u swapped=%u old_freed=%u name_ok=%u resource_ok=%u resource_model=%u resource_vt=0x%llx resource_lock=0x%llx roles=%u/%u generation=%u/%u\n",s->expected_source,s->target,s->prepare_error,s->original_parameters,s->second_parameters,s->source_unchanged,s->nonmodel_preserved,s->swapped,s->old_freed,s->name_ok,s->resource_ok,s->resource_model,s->resource_vt_rva,s->resource_lock,s->role_word_before,s->role_word_after,s->role_dword_before,s->role_dword_after);
    BOOL ok=s->swapped && !s->prepare_error && s->source_unchanged && s->nonmodel_preserved && s->old_freed && s->name_ok && s->resource_ok && s->model_after==342 && s->type_after==0 && loaded && s->status==3 && !s->error && s->request && s->reads==63 && s->restored && s->component_released && !s->inflight;
    printf("CAR_DELIVERY_TRIAL restored=%u component_released=%u inflight=%u captured=%u result=%s\n",s->restored,s->component_released,s->inflight,s->request!=0,ok ? "PASS":"INCOMPLETE");fflush(NULL);
    if(game)CloseHandle(game);UnmapViewOfFile(s);CloseHandle(mapping);ReleaseMutex(host_lock);CloseHandle(host_lock);ExitProcess(ok ? 0:3);
}
