#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include <shellapi.h>
#include "native/process_support.h"
#include "paint_clone_probe.h"
#include "build/paint_clone_probe_blob.h"
static BOOL load_probe(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+96>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-paint-clone-probe-%ls.dll",temp,PAINT_CLONE_PROBE_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(paint_clone_probe_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(paint_clone_probe_blob) &&
            ReadFile(file,bytes,sizeof(paint_clone_probe_blob),&got,NULL) && got==sizeof(paint_clone_probe_blob) && !memcmp(bytes,paint_clone_probe_blob,sizeof(paint_clone_probe_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,paint_clone_probe_blob,sizeof(paint_clone_probe_blob),&got,NULL) && got==sizeof(paint_clone_probe_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-paint-clone-probe-",21)) {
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
void entry(void) {
 int argc=0;WCHAR **argv=CommandLineToArgvW(GetCommandLineW(),&argc);uint64_t expected=0;BOOL valid=argv && argc==5 && !lstrcmpW(argv[1],L"--expected-page") && !lstrcmpW(argv[3],L"--output");
 if(valid)for(unsigned i=0;argv[2][i];i++) { unsigned digit=argv[2][i]-L'0';if(digit>9 || expected>(UINT64_MAX-digit)/10) { valid=FALSE;break; }expected=expected*10+digit; }
 WCHAR output_path[2048]={0};if(valid && wcslen(argv[4])<2048)wcscpy(output_path,argv[4]);else valid=FALSE;
 if(argv)LocalFree(argv);if(!valid || expected<0x10000 || expected>=0x800000000000ULL || (expected&7))ExitProcess(2);
 DWORD pid=target();if(!pid)ExitProcess(2);WCHAR name[96];swprintf(name,96,L"Local\\FH6PaintCloneProbeHostV1-%lu",pid);
 HANDLE mutex=CreateMutexW(NULL,TRUE,name);if(!mutex || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
 swprintf(name,96,L"Local\\FH6PaintCloneProbeV1-%lu",pid);
 HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(PaintCloneProbeShared),name);if(!mapping || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
 PaintCloneProbeShared *v=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*v));if(!v)ExitProcess(2);
 memset(v,0,sizeof(*v));v->magic=PAINT_CLONE_PROBE_MAGIC;v->bytes=sizeof(*v);v->heartbeat=GetTickCount64();v->expected_page=expected;
 HANDLE game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);BOOL loaded=game && load_probe(pid);
 printf("PAINT_CLONE_PROBE loaded=%u windows_pid=%lu no_purchase=yes expected_page=0x%llx\n",loaded,pid,expected);fflush(NULL);
 ULONGLONG start=GetTickCount64(),last=0;
 while(loaded && v->status!=3 && v->status!=4 && GetTickCount64()-start<25000) {
  if(WaitForSingleObject(game,0)!=WAIT_TIMEOUT) { DWORD code=0;GetExitCodeProcess(game,&code);printf("PAINT_CLONE_PROBE game_exited=1 code=0x%lx\n",code);break; }
  v->heartbeat=GetTickCount64();if(v->heartbeat-last>=1000) { last=v->heartbeat;
   printf("PAINT_CLONE_PROGRESS status=%u error=%u requested=%u active=%u detached=%u inflight=%u pending=%u\n",v->status,v->error,v->requested,v->after_active,v->detached,v->inflight,v->pending);fflush(NULL); }
  Sleep(50);
 }
 v->heartbeat=0;BOOL ok=loaded && v->status==3 && !v->error && v->requested && v->detached && v->released && !v->inflight && !v->pending;
 if(ok) {
  HANDLE f=CreateFileW(output_path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);DWORD got=0;
  ok=f!=INVALID_HANDLE_VALUE && v->payload_bytes && v->payload_bytes<=PAINT_CLONE_MAX_BYTES &&
   WriteFile(f,v->payload,v->payload_bytes,&got,NULL) && got==v->payload_bytes;
  if(f!=INVALID_HANDLE_VALUE)CloseHandle(f);
 }
 printf("PAINT_CLONE_PROBE status=%u error=%u owner=%u invoke=%u model=%u before_active=%u after_active=%u requested=%u independent=%u colours=%u source_unchanged=%u source_refs_before=%u source_refs_after=%u payload_bytes=%u released=%u inflight=%u pending=%u result=%s\n",v->status,v->error,v->owner_thread,v->invoke_thread,v->model,v->before_active,v->after_active,v->requested,v->independent,v->colours,v->source_unchanged,v->source_refs_before,v->source_refs_after,v->payload_bytes,v->released,v->inflight,v->pending,ok ? "PASS":"INCOMPLETE");fflush(NULL);ExitProcess(ok ? 0:3);
}
