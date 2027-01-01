#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include <shellapi.h>
#include "native/process_support.h"
#include "bitmap_asset_probe_v6.h"
_Static_assert(sizeof(BitmapAssetProbeShared)==6920,"Bitmap V6 private mount report ABI");


#include "build/bitmap_asset_probe_v6_blob.h"
static BOOL load_probe(DWORD pid)
{
    WCHAR temp[MAX_PATH],path[MAX_PATH];DWORD length=GetTempPathW(MAX_PATH,temp);
    if(!length || length+160>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-bitmap-asset-probe-v6-%ls.dll",temp,BITMAP_ASSET_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD got=0;unsigned char *bytes=HeapAlloc(GetProcessHeap(),0,sizeof(bitmap_asset_probe_v6_blob));
        BOOL ok=bytes && GetFileSize(file,NULL)==sizeof(bitmap_asset_probe_v6_blob) &&
            ReadFile(file,bytes,sizeof(bitmap_asset_probe_v6_blob),&got,NULL) && got==sizeof(bitmap_asset_probe_v6_blob) && !memcmp(bytes,bitmap_asset_probe_v6_blob,sizeof(bitmap_asset_probe_v6_blob));
        if(bytes)HeapFree(GetProcessHeap(),0,bytes);CloseHandle(file);if(!ok)return FALSE;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD got=0;BOOL ok=WriteFile(file,bitmap_asset_probe_v6_blob,sizeof(bitmap_asset_probe_v6_blob),&got,NULL) && got==sizeof(bitmap_asset_probe_v6_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE local=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *name=wcsrchr(local_path,L'\\');name=name ? name+1:local_path;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    uintptr_t remote_loader=0,resident=0;BOOL foreign=FALSE;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(snapshot,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-bitmap-asset-probe-v6-",sizeof(L"fh6-bitmap-asset-probe-v6-")/sizeof(WCHAR)-1)) {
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
    printf("BITMAP_ASSET_LOADER wait=0x%lx exit=0x%lx error=%lu\n",wait,code,ok ? 0:GetLastError());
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
 DWORD pid=target();if(!pid)ExitProcess(2);WCHAR name[96];swprintf(name,96,L"Local\\FH6BitmapAssetProbeHostV6-%lu",pid);
 HANDLE mutex=CreateMutexW(NULL,TRUE,name);if(!mutex || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
 swprintf(name,96,L"Local\\FH6BitmapAssetProbeV6-%lu",pid);
 HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(BitmapAssetProbeShared),name);
 if(!mapping || GetLastError()==ERROR_ALREADY_EXISTS)ExitProcess(2);
 BitmapAssetProbeShared *v=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*v));if(!v)ExitProcess(2);
 memset(v,0,sizeof(*v));v->magic=BITMAP_ASSET_MAGIC;v->bytes=sizeof(*v);v->heartbeat=GetTickCount64();
 static const char *paths[4]={"game:\\Media\\Stripped\\RC0\\Thumbnail_342_Big.png",
 "game:\\media\\fh6mp_live\\stock-control-v6.png",
 "game:\\media\\fh6mp_live\\yellow-compiled-v6.png",
 "game:\\media\\FH6MP_Preview\\f50-yellow-native.png"};
 for(unsigned i=0;i<4;i++)strcpy(v->cases[i].uri,paths[i]);
 HANDLE game=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);BOOL loaded=game && load_probe(pid);
 printf("BITMAP_ASSET loaded=%u windows_pid=%lu no_ui_changes=yes cases=stock_png,private_mount_stock,private_mount_yellow,old_game_negative\n",loaded,pid);fflush(NULL);
 ULONGLONG start=GetTickCount64(),last=0;
 while(loaded && v->status!=3 && v->status!=4 && GetTickCount64()-start<35000) {
  if(WaitForSingleObject(game,0)!=WAIT_TIMEOUT)break;
  v->heartbeat=GetTickCount64();if(v->heartbeat-last>=1000) { last=v->heartbeat;
   printf("BITMAP_ASSET_PROGRESS status=%u error=%u stage=%u polls=%u ready=%u created=%u released=%u inflight=%u pending=%u\n",v->status,v->error,v->stage,v->polls,v->ready_count,v->created,v->released,v->inflight,v->pending_job);fflush(NULL); }
  Sleep(50);
 }
 v->heartbeat=0;
 HANDLE output=CreateFileW(output_path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);DWORD got=0;
 BOOL wrote=output!=INVALID_HANDLE_VALUE && WriteFile(output,v,sizeof(*v),&got,NULL) && got==sizeof(*v);
 if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);
 BOOL ok=loaded && wrote && v->status==3 && !v->error && v->created==4 && v->released==4 && v->mount_close && v->manager_released && !v->inflight && !v->pending_job;
 for(unsigned i=0;i<4;i++) {
  BitmapAssetCase *c=v->cases+i;
  printf("BITMAP_ASSET_CASE case=%u submitted=%u state=%u/%u pending44=%u bitmap_ac=%u ready=%u width=%.0f height=%.0f payload_bytes=%llu ever_payload=%u ever_bytes=%llu states_seen=0x%x uri=%s normalized=%s resolved=%s\n",i,c->submitted,c->state34,c->state35,c->pending44,c->bitmap_ac,c->ready,(double)c->width,(double)c->height,c->payload_bytes,c->ever_seen_payload,c->ever_payload_bytes,c->resource_states_seen,c->uri,c->normalized,c->resolved);
 }
 printf("BITMAP_PRIVATE_MOUNT error=%u opened=%u registered=%u removed=%u released=%u close=%u filesystem=0x%llx manager=0x%llx counts=%u/%u/%u own=%u/%u/%u prefix=%u/%u/%u fs_refs=%u/%u/%u manager_refs=%u/%u/%u/%u/%u manager_released=%u flags=%u,%u/%u,%u fingerprints=%llx,%llx/%llx,%llx/%llx,%llx\n",v->mount.error,v->mount_open,v->mount.registered,v->mount.removed,v->mount.released,v->mount_close,v->mount_filesystem,v->mount.manager,v->mount.before.count,v->mount.during.count,v->mount.after.count,v->mount.before.own,v->mount.during.own,v->mount.after.own,v->mount.before.prefix_count,v->mount.during.prefix_count,v->mount.after.prefix_count,v->mount.refs_initial,v->mount.refs_mounted,v->mount.refs_after,v->manager_refs_before,v->manager_refs_pinned,v->manager_refs_mounted,v->manager_refs_before_release,v->manager_refs_after,v->manager_released,v->mount.flags_initial[0],v->mount.flags_initial[1],v->mount.flags_after[0],v->mount.flags_after[1],v->mount.before.sum,v->mount.before.xor_value,v->mount.during.sum,v->mount.during.xor_value,v->mount.after.sum,v->mount.after.xor_value);
 printf("BITMAP_ASSET status=%u error=%u stock_ready=%u compiled_ready=%u released=%u owner=%u cleanup=%u inflight=%u pending=%u result=%s\n",v->status,v->error,v->cases[0].ready,v->cases[2].ready,v->released,v->owner_thread,v->cleanup_thread,v->inflight,v->pending_job,ok ? "COMPLETE":"INCOMPLETE");
 fflush(NULL);ExitProcess(ok ? 0:3);
}
