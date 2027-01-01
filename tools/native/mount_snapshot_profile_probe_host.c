#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include <shellapi.h>
#include "native/process_support.h"
#include "mount_snapshot_profile_probe.h"
_Static_assert(sizeof(MountSnapshotProfileShared)==240,"Mount profile report ABI");
#include "build/mount_snapshot_profile_probe_blob.h"
static BOOL load_probe(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+160>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-mount-snapshot-profile-probe-v1-%ls.dll",temp,MOUNT_PROFILE_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(mount_snapshot_profile_probe_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(mount_snapshot_profile_probe_blob) &&
            ReadFile(file,bytes,sizeof(mount_snapshot_profile_probe_blob),&got,NULL) && got==sizeof(mount_snapshot_profile_probe_blob) && !memcmp(bytes,mount_snapshot_profile_probe_blob,sizeof(mount_snapshot_profile_probe_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,mount_snapshot_profile_probe_blob,sizeof(mount_snapshot_profile_probe_blob),&got,NULL) && got==sizeof(mount_snapshot_profile_probe_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-mount-snapshot-profile-probe-v1-",sizeof(L"fh6-mount-snapshot-profile-probe-v1-")/sizeof(WCHAR)-1)) {
            if(!lstrcmpiW(item.szExePath,path))resident=(uintptr_t)item.modBaseAddr;else foreign=TRUE;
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
    DWORD wait=thread ? WaitForSingleObject(thread,5000):WAIT_FAILED;BOOL finished=wait==WAIT_OBJECT_0;DWORD code=0;
    ok=finished && GetExitCodeThread(thread,&code) && code!=0;
    if(remote && (!thread || finished))VirtualFreeEx(process,remote,0,MEM_RELEASE);
    printf("MOUNT_PROFILE_LOADER wait=0x%lx exit=0x%lx error=%lu\n",wait,code,ok ? 0:GetLastError());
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
void entry(void) {
 int argc=0;WCHAR **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
 BOOL valid=argv && argc==3 && !lstrcmpW(argv[1],L"--output");
 WCHAR output_path[2048]={0};if(valid && wcslen(argv[2])<2048)wcscpy(output_path,argv[2]);else valid=FALSE;
 if(argv)LocalFree(argv);if(!valid)ExitProcess(2);
 DWORD pid=target();if(!pid)ExitProcess(2);WCHAR name[96];swprintf(name,96,L"Local\\FH6MountSnapshotProfileHostV1-%lu",pid);
 HANDLE mutex=CreateMutexW(NULL,TRUE,name);if(!mutex || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
 swprintf(name,96,L"Local\\FH6MountSnapshotProfileProbeV1-%lu",pid);
 HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(MountSnapshotProfileShared),name);
 if(!mapping || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
 MountSnapshotProfileShared *v=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*v));if(!v)ExitProcess(2);
 memset(v,0,sizeof(*v));v->magic=MOUNT_PROFILE_MAGIC;v->bytes=sizeof(*v);v->heartbeat=GetTickCount64();
 HANDLE game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);BOOL loaded=game && load_probe(pid);
 printf("MOUNT_PROFILE loaded=%u windows_pid=%lu read_only=yes owner_callbacks=1 snapshots=full,fast\n",loaded,pid);fflush(NULL);
 ULONGLONG start=GetTickCount64();
 while(loaded && v->status!=3 && v->status!=4 && GetTickCount64()-start<15000) {
  if(WaitForSingleObject(game,0)!=WAIT_TIMEOUT)break;v->heartbeat=GetTickCount64();Sleep(20);
 }
 v->heartbeat=0;
 HANDLE output=CreateFileW(output_path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);DWORD got=0;
 BOOL wrote=output!=INVALID_HANDLE_VALUE && WriteFile(output,v,sizeof(*v),&got,NULL) && got==sizeof(*v);
 if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);
 BOOL ok=loaded && wrote && v->status==3 && !v->error && v->comparable && v->callback_count==1 && v->manager_released && !v->inflight && !v->pending_job;
 MountProfileSample *samples[2]={&v->full,&v->fast};
 for(unsigned i=0;i<2;i++) { MountProfileSample *s=samples[i];
  printf("MOUNT_PROFILE_SAMPLE kind=%s success=%u ms=%.3f ticks=%llu reads=%llu bytes=%llu count=%u own=%u prefix_count=%u sum=0x%llx xor=0x%llx\n",i ? "fast":"full",s->success,s->milliseconds,s->ticks,s->reads,s->read_bytes,s->count,s->own,s->prefix_count,s->sum,s->xor_value);
 }
 printf("MOUNT_PROFILE status=%u error=%u comparable=%u owner=%u invoke=%u callback_count=%u callback_ticks=%llu frequency=%llu refs=%u/%u/%u/%u released=%u inflight=%u pending=%u result=%s\n",v->status,v->error,v->comparable,v->owner_thread,v->invoke_thread,v->callback_count,v->callback_ticks,v->frequency,v->manager_refs_before,v->manager_refs_pinned,v->manager_refs_before_release,v->manager_refs_after,v->manager_released,v->inflight,v->pending_job,ok ? "COMPLETE":"INCOMPLETE");
 fflush(NULL);ExitProcess(ok ? 0:3);
}
