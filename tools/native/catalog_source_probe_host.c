/* Explicit private-instance observer host; no executable-code hooks. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"
#include "car_delivery_trial.h"
#include "catalog_source_probe.h"
#include "catalog_source_probe_v2.h"
#include "car_delivery_trial_legacy.h"
#include "car_cache_observer.h"
#include <shellapi.h>
#include "car_cache_observer_legacy.h"
#include "build/catalog_source_probe_blob.h"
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
static BOOL trial_v2_retired(DWORD pid)
{
    WCHAR name[96];swprintf(name,96,L"Local\\FH6CarDeliveryTrialV2-%lu",pid);
    HANDLE h=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    const DeliveryTrialShared *v=h ? MapViewOfFile(h,FILE_MAP_READ,0,0,sizeof(*v)):NULL;
    BOOL ok=v && v->magic==DELIVERY_TRIAL_MAGIC && v->bytes==sizeof(*v) && v->status==3 && !v->error &&
        v->restored==1 && v->component_released==1 && v->inflight==0 && v->swapped && v->old_freed && !v->prepare_error && v->source_unchanged && v->nonmodel_preserved;
    if(ok) {
        HANDLE process=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        MODULEENTRY32W m={.dwSize=sizeof(m)};HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);uintptr_t base=0,vt=0;
        if(snap!=INVALID_HANDLE_VALUE && Module32FirstW(snap,&m))do { if(!lstrcmpiW(m.szModule,L"forzahorizon6.exe"))base=(uintptr_t)m.modBaseAddr; }while(Module32NextW(snap,&m));
        ok=process && base && read_exact(process,(uintptr_t)v->module,&vt,8) && vt==base+0x693C1B8;
        if(process)CloseHandle(process);if(snap!=INVALID_HANDLE_VALUE)CloseHandle(snap);
    }
    if(v)UnmapViewOfFile(v);if(h)CloseHandle(h);return ok;
}
static BOOL catalog_v2_inert(DWORD pid) {
 WCHAR name[96];swprintf(name,96,L"Local\\FH6CatalogSourceProbeV2-%lu",pid);
 HANDLE h=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
 const CatalogSourceProbeV2Shared *v=h ? MapViewOfFile(h,FILE_MAP_READ,0,0,sizeof(*v)):NULL;
 BOOL ok=v && v->magic==CATALOG_PROBE_V2_MAGIC && v->bytes==sizeof(*v) && v->status==4 && v->error==14 &&
 v->source_released==1 && v->page_released==1 && v->inflight==0 && v->pending_job==0 && v->stage==80 &&
 v->query_returned==1 && v->row==0;
 if(v)UnmapViewOfFile(v);if(h)CloseHandle(h);return ok;
}
static BOOL load_probe(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+96>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-catalog-source-probe-%ls.dll",temp,CATALOG_PROBE_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(catalog_source_probe_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(catalog_source_probe_blob) &&
            ReadFile(file,bytes,sizeof(catalog_source_probe_blob),&got,NULL) && got==sizeof(catalog_source_probe_blob) && !memcmp(bytes,catalog_source_probe_blob,sizeof(catalog_source_probe_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,catalog_source_probe_blob,sizeof(catalog_source_probe_blob),&got,NULL) && got==sizeof(catalog_source_probe_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-catalog-source-probe-",24)) {
            if(!lstrcmpiW(item.szExePath,path))resident=(uintptr_t)item.modBaseAddr;
            else if(!lstrcmpiW(item.szModule,L"fh6-catalog-source-probe-d9669f790225330c921870a4ebc675e8cda5819a0391d3c3afbcbe5bae20e249.dll")) {
                static const BYTE expected[32]={0xd9,0x66,0x9f,0x79,0x02,0x25,0x33,0x0c,0x92,0x18,0x70,0xa4,0xeb,0xc6,0x75,0xe8,0xcd,0xa5,0x81,0x9a,0x03,0x91,0xd3,0xc3,0xaf,0xbc,0xbe,0x5b,0xae,0x20,0xe2,0x49};
                BYTE digest[32];if(!hash_file(item.szExePath,digest) || memcmp(digest,expected,32) || !catalog_v2_inert(pid))foreign=TRUE;
            } else foreign=TRUE;
        } else if(!wcsncmp(item.szModule,L"fh6-car-delivery-trial-",23)) {
            BYTE digest[32];BOOL known=FALSE;
            if(!lstrcmpiW(item.szModule,L"fh6-car-delivery-trial-99fd2aed96d2545c9022b98ef9cf34cff80f03d8a58c3173cc3f75f407cb6f39.dll")) {
                static const BYTE expected[32]={0x99,0xfd,0x2a,0xed,0x96,0xd2,0x54,0x5c,0x90,0x22,0xb9,0x8e,0xf9,0xcf,0x34,0xcf,0xf8,0x0f,0x03,0xd8,0xa5,0x8c,0x31,0x73,0xcc,0x3f,0x75,0xf4,0x07,0xcb,0x6f,0x39};
                known=hash_file(item.szExePath,digest) && !memcmp(digest,expected,32) && trial_v1_retired(pid);
            } else if(!lstrcmpiW(item.szModule,L"fh6-car-delivery-trial-1ffeaaa29690212369e1941ac03001a9aa326fb4abf90e3836342a62ac8cc4ff.dll")) {
                static const BYTE expected[32]={0x1f,0xfe,0xaa,0xa2,0x96,0x90,0x21,0x23,0x69,0xe1,0x94,0x1a,0xc0,0x30,0x01,0xa9,0xaa,0x32,0x6f,0xb4,0xab,0xf9,0x0e,0x38,0x36,0x34,0x2a,0x62,0xac,0x8c,0xc4,0xff};
                known=hash_file(item.szExePath,digest) && !memcmp(digest,expected,32) && trial_v2_retired(pid);
            }
            if(!known)foreign=TRUE;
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
void entry(void) {
 DWORD pid=target();if(!pid)ExitProcess(2);WCHAR name[96];
 swprintf(name,96,L"Local\\FH6CatalogSourceProbeHostV3-%lu",pid);
 HANDLE host=CreateMutexW(NULL,TRUE,name);if(!host || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
 swprintf(name,96,L"Local\\FH6CatalogSourceProbeV3-%lu",pid);
 HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(CatalogSourceProbeShared),name);
 if(!mapping || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
 CatalogSourceProbeShared *s=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*s));if(!s)ExitProcess(2);
 memset(s,0,sizeof(*s));s->magic=CATALOG_PROBE_MAGIC;s->bytes=sizeof(*s);s->heartbeat=GetTickCount64();
 HANDLE game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
 ULONGLONG start=GetTickCount64();stamp("host_start",0,start,start);BOOL loaded=game && load_probe(pid);
 printf("CATALOG_PROBE loaded=%u windows_pid=%lu target=342 predicate=Garage.Id=342 page_changes=no code_writes=no\n",loaded,pid);fflush(NULL);
 while(loaded && s->status!=3 && s->status!=4 && GetTickCount64()-start<60000) {
  if(WaitForSingleObject(game,0)!=WAIT_TIMEOUT) { DWORD code=0;BOOL got=GetExitCodeProcess(game,&code);printf("CATALOG_PROBE game_exited=1 exit_read=%u code=0x%lx\n",got,code);break; }
  s->heartbeat=GetTickCount64();
  static ULONGLONG last=0;if(GetTickCount64()-last>=1000) { last=GetTickCount64();
   printf("CATALOG_STAGE stage=%u status=%u error=%u inflight=%u pending=%u query_entered=%u query_returned=%u stage_tick=%llu\n",s->stage,s->status,s->error,s->inflight,s->pending_job,s->query_entered,s->query_returned,s->stage_ms);fflush(NULL); }
  Sleep(50);
 }
 s->heartbeat=0;stamp("host_end",0,GetTickCount64(),start);
 printf("CATALOG_PROBE status=%u error=%u source=0x%llx source_vt=0x%llx data=0x%llx data_vt=0x%llx row=0x%llx row_vt=0x%llx polls=%u ready=%u count=%u model=%u id=%u source_pin=%u owner=%u create_tid=%u poll_tid=%u cleanup_tid=%u row_released=%u source_released=%u inflight=%u\n",s->status,s->error,s->source,s->source_vt,s->data,s->data_vt,s->row,s->row_vt,s->polls,s->ready,s->data_count,s->model,s->id,s->source_pin_valid,s->owner_thread,s->create_thread,s->poll_thread,s->cleanup_thread,s->row_released,s->source_released,s->inflight);
 printf("CATALOG_PROVIDER page=0x%llx page_vt=0x%llx provider=0x%llx provider_vt=0x%llx provider_data=0x%llx pinned=%u released=%u query_entered=%u query_returned=%u enter_tick=%llu return_tick=%llu stage=%u pending=%u\n",s->page,s->page_vt,s->provider,s->provider_vt,s->provider_data,s->page_pinned,s->page_released,s->query_entered,s->query_returned,s->query_entered_ms,s->query_returned_ms,s->stage,s->pending_job);
 printf("CATALOG_FUTURE pointer=0x%llx vt=0x%llx valid=%u done=%u result=0x%llx predicate=0x%llx ready=%u data_reads=%u data=0x%llx data_vt=0x%llx\n",s->future,s->future_vt,s->future_valid,s->future_done,s->future_result,s->predicate,s->ready,s->data_reads,s->data,s->data_vt);
 stamp("native_stage",s->stage_utc,s->stage_ms,start);
 BOOL ok=loaded && s->status==3 && !s->error && s->model==342 && s->id==342 && s->source_pin_valid && s->row_released && s->source_released && s->page_released && s->query_returned && !s->inflight && !s->pending_job;
 printf("CATALOG_PROBE result=%s\n",ok ? "PASS":"INCOMPLETE");fflush(NULL);ExitProcess(ok ? 0:3);
}
