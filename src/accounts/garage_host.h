#pragma once
#include <tlhelp32.h>
#include <wchar.h>
#include "accounts/garage_filter_shared.h"
#include "build/garage_filter_blob.h"
_Static_assert(offsetof(GarageFilterShared,delivery_serial)%8==0,"atomic delivery fence alignment");
static struct {
    HANDLE mapping,mutex,owner;GarageFilterShared *shared;DWORD pid;
    BOOL attempted,loaded;uint32_t reported_status,reported_count,reported_missing;
    uint64_t selection_serial;
    BOOL delivery_active,delivery_ready;
    uint32_t delivery_target;
    BOOL delivery_known;
    uint64_t delivery_generation,delivery_fence;
    unsigned char delivery_session[16];
} garage_host;
/* A catalogue load must never publish the temporary native donor when stock
 * preparation fails. Transfer alone is insufficient: sample the target model
 * before requesting its exact instance grant. A newer native commit or leave
 * clears this gate. A busy bridge may reuse a coherent cached decision only
 * while its atomically observed delivery-intent fence and session agree. */
static BOOL garage_host_delivery_blocked(const AccountView *account,uint64_t now,uint32_t model)
{
    if(!account->active || !garage_host.loaded || !garage_host.shared) {
        garage_host.delivery_active=garage_host.delivery_known=FALSE;return FALSE;
    }
    if(WaitForSingleObject(garage_host.mutex,0)!=WAIT_OBJECT_0) {
        uint64_t fence=(uint64_t)InterlockedCompareExchange64(
            (volatile LONG64 *)&garage_host.shared->delivery_serial,0,0);
        if(!garage_host.delivery_known || garage_host.delivery_generation!=account->generation ||
           !auth_equal(garage_host.delivery_session,account->session,16) || fence!=garage_host.delivery_fence)return TRUE;
        return garage_host.delivery_active && (!garage_host.delivery_ready || model!=garage_host.delivery_target);
    }
    const GarageFilterShared *s=garage_host.shared;
    if(!s->enabled) {
        garage_host.delivery_active=garage_host.delivery_known=FALSE;ReleaseMutex(garage_host.mutex);return FALSE;
    }
    BOOL live=s->magic==GARAGE_FILTER_MAGIC && s->bytes==sizeof(*s) && s->heartbeat &&
        now>=s->heartbeat && now-s->heartbeat<=GARAGE_FILTER_TTL &&
        ((!s->committed.serial && !garage_host.delivery_active) ||
         (s->committed.generation==account->generation && auth_equal(s->committed.session,account->session,16)));
    if(!live) { garage_host.delivery_known=FALSE;ReleaseMutex(garage_host.mutex);return TRUE; }
    garage_host.delivery_active=live && s->delivery_serial && s->delivery_serial==s->committed.serial &&
        s->delivery_target==s->committed.model;
    /* Status3 means the independent descriptor was transferred, not a load ACK. */
    garage_host.delivery_ready=s->delivery_status==3;
    garage_host.delivery_target=s->delivery_target;
    garage_host.delivery_generation=account->generation;
    memcpy(garage_host.delivery_session,account->session,16);
    garage_host.delivery_fence=s->delivery_serial;garage_host.delivery_known=TRUE;
    BOOL blocked=garage_host.delivery_active && (!garage_host.delivery_ready || model!=garage_host.delivery_target);
    ReleaseMutex(garage_host.mutex);return blocked;
}
/* Only an observed native Get In Car callback publishes a commit. Hovered
 * selection metadata is deliberately ignored. Revalidate against this account
 * and a complete current inventory before requesting the exact server copy. */
static BOOL garage_host_selection(const AccountView *account,const GarageView *view,uint64_t now,
                                 uint32_t *model,unsigned char instance[16])
{
    if(!garage_host.loaded || !garage_host.shared ||
       WaitForSingleObject(garage_host.mutex,0)!=WAIT_OBJECT_0)return FALSE;
    GarageSelectionCommit event=garage_host.shared->committed;
    BOOL enabled=garage_host.shared->enabled && garage_host.shared->heartbeat &&
        now>=garage_host.shared->heartbeat && now-garage_host.shared->heartbeat<=GARAGE_FILTER_TTL;
    ReleaseMutex(garage_host.mutex);
    AccountViewTicket ticket=account_view_ticket(account);
    if(!enabled || !event.serial || event.serial<=garage_host.selection_serial ||
       !account_view_current(account,&ticket,now) || !garage_view_current(view,account->session,now) ||
       view->revision!=account->snapshot.revision || event.generation!=account->generation ||
       event.revision>view->revision || !auth_equal(event.session,account->session,16) || !event.model)return FALSE;
    for(unsigned i=0;i<view->count;i++)if(view->cars[i].model==event.model &&
            auth_equal(view->cars[i].id,event.instance,16)) {
        *model=event.model;memcpy(instance,event.instance,16);garage_host.selection_serial=event.serial;
        return TRUE;
    }
    return FALSE;
}
/* Recover an exact physical copy after transport reconnect. The native hint
 * survives sessions but must match this session's complete owned inventory;
 * ordinary car-use request/ACK still supplies all driving authorization. */
static BOOL garage_host_resume_selection(const AccountView *account,const GarageView *view,
                                        uint32_t physical_model,uint64_t now,unsigned char instance[16])
{
    AccountViewTicket ticket=account_view_ticket(account);
    if(!physical_model || !account_view_current(account,&ticket,now) ||
       !garage_view_current(view,account->session,now) || view->count>GARAGE_LIMIT ||
       view->revision!=account->snapshot.revision || !garage_host.loaded || !garage_host.shared ||
       WaitForSingleObject(garage_host.mutex,0)!=WAIT_OBJECT_0)return FALSE;
    GarageFilterShared *s=garage_host.shared;
    BOOL enabled=s->magic==GARAGE_FILTER_MAGIC && s->bytes==sizeof(*s) && s->enabled && s->heartbeat &&
        now>=s->heartbeat && now-s->heartbeat<=GARAGE_FILTER_TTL &&
        account_view_current(&s->account,&ticket,now) &&
        auth_equal(s->account.room,account->room,16) && !memcmp(s->account.account,account->account,ACCOUNT_HASH_BYTES) &&
        garage_presentation_current(&s->view,account,now);
    GarageEntry hint={.model=s->resume_model,.paint_kind=s->resume_paint_kind,.paint_index=s->resume_paint_index};
    memcpy(hint.id,s->resume_instance,16);
    ReleaseMutex(garage_host.mutex);
    if(!enabled || hint.model!=physical_model || !auth_nonzero(hint.id,16) ||
       hint.paint_kind>1 || hint.paint_index>65535 || (!hint.paint_kind && hint.paint_index))return FALSE;
    for(unsigned i=0;i<view->count;i++)if(view->cars[i].model==hint.model &&
       auth_equal(view->cars[i].id,hint.id,16) && view->cars[i].paint_kind==hint.paint_kind &&
       view->cars[i].paint_index==hint.paint_index) {
        memcpy(instance,hint.id,16);return TRUE;
    }
    return FALSE;
}
static BOOL garage_host_load(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+96>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-garage-filter-%ls.dll",temp,GARAGE_FILTER_SHA);
    WCHAR retired_path[MAX_PATH];
    swprintf(retired_path,MAX_PATH,L"%lsfh6-garage-filter-e409caad1eae35080690665ea44a183d64b649fd04da733f965f1ae21a98ee22.dll",temp);
    WCHAR retired_index_path[MAX_PATH];
    swprintf(retired_index_path,MAX_PATH,L"%lsfh6-garage-filter-29ac7cdc1ae30212ea0a675cfd3f01fd58ebc3178e39f5c7a05036c85ad48e72.dll",temp);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(garage_filter_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(garage_filter_blob) &&
            ReadFile(file,bytes,sizeof(garage_filter_blob),&got,NULL) && got==sizeof(garage_filter_blob) && !memcmp(bytes,garage_filter_blob,sizeof(garage_filter_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,garage_filter_blob,sizeof(garage_filter_blob),&got,NULL) && got==sizeof(garage_filter_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-garage-filter-",18)) {
            if(!lstrcmpiW(item.szExePath,path))resident=(uintptr_t)item.modBaseAddr;
            /* This exact predecessor cooperatively restored58rows and the
             * original groups, then stopped. Private live proof:
             * garage-filter-live-20261106/first-cleanup.png and rows-twb843p4. */
            else if(lstrcmpiW(item.szExePath,retired_path) && lstrcmpiW(item.szExePath,retired_index_path))foreign=TRUE;
            /* Exact29ac7cdc also restored58rows after server shutdown and
             * stopped; second-header-cleanup.json and rows-mg1jl1qh prove it. */
        }
        if(!lstrcmpiW(item.szModule,name) && (uintptr_t)loader-(uintptr_t)local<item.modBaseSize)
            remote_loader=(uintptr_t)item.modBaseAddr+(uintptr_t)loader-(uintptr_t)local;
    }while(Module32NextW(snapshot,&item));
    CloseHandle(snapshot);if(foreign || !remote_loader)return FALSE;
    HANDLE process=OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_WRITE|PROCESS_VM_READ,FALSE,pid);
    if(!process)return FALSE;
    if(resident) {
        HMODULE probe=LoadLibraryExW(path,NULL,DONT_RESOLVE_DLL_REFERENCES);
        FARPROC enable=probe ? GetProcAddress(probe,"GarageFilterEnable"):NULL;
        uintptr_t target=enable ? resident+(uintptr_t)enable-(uintptr_t)probe:0;if(probe)FreeLibrary(probe);
        HANDLE thread=target ? CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)target,NULL,0,NULL):NULL;
        DWORD create_error=thread ? 0:GetLastError(),code=99;
        DWORD waited=thread ? WaitForSingleObject(thread,5000):WAIT_FAILED;
        BOOL got=thread && GetExitCodeThread(thread,&code);
        BOOL ok=thread && waited==WAIT_OBJECT_0 && got && code==0;
        printf("GARAGE_RESUME target=%llx thread=%s create_error=%lu wait=%lu exit_read=%u exit=%lu\n",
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
static BOOL garage_host_retire_wait(DWORD milliseconds)
{
    if(!garage_host.shared)return TRUE;
    DWORD locked=WaitForSingleObject(garage_host.mutex,milliseconds);
    if(locked!=WAIT_OBJECT_0 && locked!=WAIT_ABANDONED)return FALSE;
    garage_host.shared->enabled=0;garage_host.shared->heartbeat=0;
    ReleaseMutex(garage_host.mutex);return TRUE;
}
/* Keep the mapping, producer ownership and native recovery references alive.
 * Retirement only revokes input; existing close still waits for restoration. */
static BOOL garage_host_retire(void) { return garage_host_retire_wait(0); }
static void garage_host_close(void)
{
    garage_host_retire_wait(1000);
    BOOL restored=!garage_host.loaded;ULONGLONG start=GetTickCount64();
    while(garage_host.loaded && GetTickCount64()-start<5000) {
        if(WaitForSingleObject(garage_host.mutex,10)==WAIT_OBJECT_0) {
            restored=garage_host.shared->status==GARAGE_FILTER_STOPPED && !garage_host.shared->error;
            ReleaseMutex(garage_host.mutex);if(restored)break;
        }
        Sleep(20);
    }
    if(garage_host.loaded) { printf("GARAGE_UI restored=%s\n",restored ? "yes":"pending");fflush(NULL); }
    if(garage_host.shared)UnmapViewOfFile(garage_host.shared);
    if(garage_host.mapping)CloseHandle(garage_host.mapping);if(garage_host.mutex)CloseHandle(garage_host.mutex);
    if(garage_host.owner) { ReleaseMutex(garage_host.owner);CloseHandle(garage_host.owner); }
    memset(&garage_host,0,sizeof(garage_host));
}
static BOOL garage_host_start(DWORD pid)
{
    WCHAR name[96],lock[96];garage_filter_names(pid,name,lock);
    WCHAR owner[96];swprintf(owner,96,L"Local\\FH6MP.Garage.Producer.1.%lu",pid);
    garage_host.owner=CreateMutexW(NULL,TRUE,owner);
    if(!garage_host.owner)return FALSE;
    if(GetLastError()==ERROR_ALREADY_EXISTS) { CloseHandle(garage_host.owner);garage_host.owner=NULL;return FALSE; }
    garage_host.mutex=CreateMutexW(NULL,FALSE,lock);
    garage_host.mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(GarageFilterShared),name);
    BOOL existing=GetLastError()==ERROR_ALREADY_EXISTS;
    if(!garage_host.mapping || !garage_host.mutex)return FALSE;
    garage_host.shared=MapViewOfFile(garage_host.mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(GarageFilterShared));
    if(!garage_host.shared || WaitForSingleObject(garage_host.mutex,1000)!=WAIT_OBJECT_0)return FALSE;
    BOOL ready=!existing || (garage_host.shared->magic==GARAGE_FILTER_MAGIC && garage_host.shared->bytes==sizeof(GarageFilterShared) &&
                            !garage_host.shared->heartbeat && garage_host.shared->status==GARAGE_FILTER_STOPPED);
    if(ready) {
        memset(garage_host.shared,0,sizeof(GarageFilterShared));garage_host.shared->magic=GARAGE_FILTER_MAGIC;
        garage_host.shared->bytes=sizeof(GarageFilterShared);garage_host.shared->producer=GetCurrentProcessId();
        garage_host.shared->status=GARAGE_FILTER_STARTING;garage_host.shared->heartbeat=GetTickCount64();
    }
    ReleaseMutex(garage_host.mutex);if(!ready)return FALSE;
    garage_host.loaded=garage_host_load(pid);return garage_host.loaded;
}
static void garage_host_publish(DWORD pid,const AccountView *account,const GarageView *view,BOOL supported)
{
    /* Default quarantine after the 2026-11-06 crash remains independent of
     * the account-header preview. Only an explicitly requested garage trial
     * can load this adapter; the ordinary account flag is insufficient. */
    char diagnostic[4]={0};
    if(GetEnvironmentVariableA("FH6MP_GARAGE_UI",diagnostic,sizeof(diagnostic))!=1 || diagnostic[0]!='1') {
        if(!garage_host.attempted) {
            garage_host.attempted=TRUE;
            printf("GARAGE_UI disabled=crash-quarantine\n");fflush(NULL);
        }
        return;
    }
    if(!garage_host.attempted) {
        char enabled[4]={0};
        if(!supported || !account->active || GetEnvironmentVariableA("FH6MP_ACCOUNT_UI",enabled,sizeof(enabled))!=1 || enabled[0]!='1')return;
        garage_host.pid=pid;garage_host.attempted=TRUE;
        BOOL ok=garage_host_start(pid);
        printf("GARAGE_UI loader=%s\n",ok ? "ready":"FAILED");fflush(NULL);
        if(!ok) { garage_host_close();garage_host.attempted=TRUE;garage_host.pid=pid;return; }
        garage_host.reported_status=UINT32_MAX;
    }
    if(garage_host.pid!=pid || !garage_host.loaded || !garage_host.shared || WaitForSingleObject(garage_host.mutex,0)!=WAIT_OBJECT_0)return;
    uint64_t now=GetTickCount64();garage_host.shared->account=*account;
    garage_host.shared->enabled=supported && account->active;garage_host.shared->heartbeat=now;
    garage_presentation_set(&garage_host.shared->view,view,account,now);
    uint32_t status=garage_host.shared->status,count=garage_host.shared->displayed,missing=garage_host.shared->missing,error=garage_host.shared->error;
    ReleaseMutex(garage_host.mutex);
    if(status!=garage_host.reported_status || count!=garage_host.reported_count || missing!=garage_host.reported_missing) {
        printf("GARAGE_UI status=%u error=%u displayed=%u unavailable=%u\n",status,error,count,missing);fflush(NULL);
        garage_host.reported_status=status;garage_host.reported_count=count;garage_host.reported_missing=missing;
    }
}

/* Called only after the native model sample has an exact live server grant.
 * Hover, requested model and pending delivery never set the pause header. */
static void garage_host_active_car(const AccountView *account,const CarUse *car,
                                   uint64_t stream,uint32_t model,uint64_t now)
{
    if(!garage_host.loaded || !garage_host.shared || WaitForSingleObject(garage_host.mutex,0)!=WAIT_OBJECT_0)return;
    GarageFilterShared *s=garage_host.shared;
    BOOL valid=account->active && model && car->supported && car->allowed &&
        car_use_allowed(car,stream,model,now) && auth_nonzero(car->instance,16) &&
        s->magic==GARAGE_FILTER_MAGIC && s->bytes==sizeof(*s) && s->enabled &&
        s->account.generation==account->generation && auth_equal(s->account.session,account->session,16);
    if(valid) {
        s->active_car_model=model;memcpy(s->active_car_instance,car->instance,16);
        s->active_car_deadline=car->deadline<now+250 ? car->deadline:now+250;
        s->active_car_generation=account->generation;
        memcpy(s->active_car_session,account->session,16);
    } else {
        s->active_car_model=0;s->active_car_deadline=s->active_car_generation=0;
        memset(s->active_car_instance,0,16);memset(s->active_car_session,0,16);
    }
    ReleaseMutex(garage_host.mutex);
}
