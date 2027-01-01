#pragma once
#include <shellapi.h>
#include "startup_shared.h"
#include "startup_title.h"
#include "build/startup_native_blob.h"
static uint64_t startup_utc(void)
{ FILETIME t;GetSystemTimeAsFileTime(&t);return ((uint64_t)t.dwHighDateTime<<32)|t.dwLowDateTime; }
static DWORD startup_target(uint64_t after,HANDLE *out)
{
    DWORD pid=0;HANDLE process=NULL;
    HANDLE scan=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(scan==INVALID_HANDLE_VALUE)return 0;
    PROCESSENTRY32W item={.dwSize=sizeof(item)};
    if(Process32FirstW(scan,&item))do {
        if(lstrcmpiW(item.szExeFile,L"forzahorizon6.exe"))continue;
        HANDLE p=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ|PROCESS_VM_WRITE|PROCESS_VM_OPERATION|PROCESS_CREATE_THREAD|SYNCHRONIZE,FALSE,item.th32ProcessID);
        FILETIME created,exit,kernel,user;WCHAR path[2048];DWORD chars=2048;BYTE hash[32];
        uint64_t born=0;
        if(p && GetProcessTimes(p,&created,&exit,&kernel,&user))born=((uint64_t)created.dwHighDateTime<<32)|created.dwLowDateTime;
        if(!p || born<after || !QueryFullProcessImageNameW(p,0,path,&chars) || !hash_file(path,hash) ||
           memcmp(hash,expected_digest,32) || !known_header(p,UINT64_C(0x140000000))) {if(p)CloseHandle(p);continue;}
        if(pid) {CloseHandle(p);CloseHandle(process);process=NULL;pid=0;break;}
        pid=item.th32ProcessID;process=p;
    }while(Process32NextW(scan,&item));
    CloseHandle(scan);*out=process;return pid;
}
static int startup_inject(HANDLE process,DWORD pid)
{
    WCHAR base[MAX_PATH],path[MAX_PATH];DWORD count=GetTempPathW(MAX_PATH,base);
    if(!count || count+96>=MAX_PATH)return 0;
    swprintf(path,MAX_PATH,L"%lsfh6-startup-%ls.dll",base,STARTUP_NATIVE_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE) {
        unsigned char *data=HeapAlloc(GetProcessHeap(),0,sizeof(startup_native_blob));DWORD got=0;
        int ok=data && GetFileSize(file,NULL)==sizeof(startup_native_blob) && ReadFile(file,data,sizeof(startup_native_blob),&got,NULL) &&
            got==sizeof(startup_native_blob) && !memcmp(data,startup_native_blob,sizeof(startup_native_blob));
        if(data)HeapFree(GetProcessHeap(),0,data);CloseHandle(file);if(!ok)return 0;
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);DWORD got=0;
        if(file==INVALID_HANDLE_VALUE)return 0;
        int ok=WriteFile(file,startup_native_blob,sizeof(startup_native_blob),&got,NULL) && got==sizeof(startup_native_blob);
        CloseHandle(file);if(!ok)return 0;
    }
    FARPROC loader=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");HMODULE owner=NULL;
    if(!loader || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)loader,&owner))return 0;
    WCHAR owner_path[MAX_PATH];if(!GetModuleFileNameW(owner,owner_path,MAX_PATH))return 0;
    WCHAR *name=wcsrchr(owner_path,L'\\');name=name?name+1:owner_path;
    HANDLE scan=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(scan==INVALID_HANDLE_VALUE)return 0;
    uintptr_t remote=0;int resident=0;MODULEENTRY32W item={.dwSize=sizeof(item)};
    if(Module32FirstW(scan,&item))do {
        if(!wcsncmp(item.szModule,L"fh6-startup-",11))resident=1;
        if(!lstrcmpiW(item.szModule,name) && (uintptr_t)loader-(uintptr_t)owner<item.modBaseSize)
            remote=(uintptr_t)item.modBaseAddr+(uintptr_t)loader-(uintptr_t)owner;
    }while(Module32NextW(scan,&item));
    CloseHandle(scan);
    if(resident || !remote)return 0;
    SIZE_T bytes=(wcslen(path)+1)*sizeof(WCHAR),written=0;
    void *allocation=VirtualAllocEx(process,NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    int ok=allocation && WriteProcessMemory(process,allocation,path,bytes,&written) && written==bytes;
    HANDLE thread=ok?CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)remote,allocation,0,NULL):NULL;
    DWORD exit_code=0;int finished=thread && WaitForSingleObject(thread,5000)==WAIT_OBJECT_0;
    ok=finished && GetExitCodeThread(thread,&exit_code) && exit_code;
    if(allocation && (!thread||finished))VirtualFreeEx(process,allocation,0,MEM_RELEASE);
    if(thread)CloseHandle(thread);return ok;
}
static int startup_run(void)
{
    /* Only a fresh launcher-created --startup ticket reaches this path. A
     * direct Steam/exe launch never creates this helper or changes game files. */
    int argc=0;WCHAR **argv=CommandLineToArgvW(GetCommandLineW(),&argc);uint64_t after=0;
    if(argv && argc==3 && !lstrcmpW(argv[1],L"--startup")) {
        const WCHAR *p=argv[2];
        while(*p>=L'0' && *p<=L'9') {
            uint64_t digit=(uint64_t)(*p-L'0');
            if(after>(UINT64_MAX-digit)/10) {after=0;break;}
            after=after*10+digit;++p;
        }
        if(*p)after=0;
    }
    if(argv)LocalFree(argv);
    uint64_t utc=startup_utc();
    if(!after || utc<after || utc-after>UINT64_C(1200000000)) {puts("STARTUP_REFUSED=launch-ticket");return 2;}
    DWORD pid=0;HANDLE process=NULL;uint64_t began=GetTickCount64();
    while(GetTickCount64()-began<15000 && !(pid=startup_target(after,&process)))Sleep(20);
    if(!pid){puts("STARTUP_REFUSED=new-supported-game-unavailable");return 2;}
    WCHAR name[96],lock[96];startup_names(pid,name,lock);HANDLE mutex=CreateMutexW(NULL,FALSE,lock);
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(StartupShared),name);
    int existing=GetLastError()==ERROR_ALREADY_EXISTS;
    StartupShared *s=mapping?MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*s)):NULL;
    if(!mutex || !s || existing || WaitForSingleObject(mutex,1000)!=WAIT_OBJECT_0) {
        if(s)UnmapViewOfFile(s);if(mapping)CloseHandle(mapping);if(mutex)CloseHandle(mutex);
        CloseHandle(process);puts("STARTUP_REFUSED=bridge");return 2;
    }
    memset(s,0,sizeof(*s));s->magic=STARTUP_MAGIC;s->bytes=sizeof(*s);s->producer=GetCurrentProcessId();s->enabled=1;s->heartbeat=GetTickCount64();
    s->flow_enabled=1; /* Proven native launcher-to-driving startup. */
    ReleaseMutex(mutex);
    if(!startup_inject(process,pid)) {
        if(WaitForSingleObject(mutex,1000)==WAIT_OBJECT_0) {s->enabled=0;s->heartbeat=0;ReleaseMutex(mutex);}
        UnmapViewOfFile(s);CloseHandle(mapping);CloseHandle(mutex);CloseHandle(process);
        puts("STARTUP_REFUSED=load");return 2;
    }
    printf("STARTUP_ATTACHED pid=%lu launcher_ticket=yes\n",(unsigned long)pid);fflush(NULL);
    uint32_t last_state=UINT32_MAX,last_title=UINT32_MAX;
    uint64_t loading_since=0;int result=1;
    StartupFlowDiagnostics last_flow={0};uint32_t last_hook=UINT32_MAX,last_hook_error=UINT32_MAX;
    int native_loading=0;uint32_t last_stop=UINT32_MAX,last_context=UINT32_MAX;
    StartupHouseDiagnostics last_house={0};
    while(GetTickCount64()-began<110000 && WaitForSingleObject(process,0)==WAIT_TIMEOUT) {
        uint64_t now=GetTickCount64();
        if(WaitForSingleObject(mutex,100)==WAIT_OBJECT_0) {
            s->heartbeat=now;
            if(s->status!=last_state) {
                printf("STARTUP_LOGOS status=%u error=%u hooked=%u called=%u entries=%u changed=%u restored=%u\n",s->status,s->error,s->hooked,s->called,s->entries,s->changed,s->restored);
                if(s->called && s->status>=3) {
                    StartupDiagnostics *d=&s->diagnostic;
                    printf("STARTUP_LAYOUT refusal=%u count=%u entry=%u flags=%x writable=%u readable=%u config=%llx path_length=%llu path_capacity=%llu path=%.95s\n",
                        d->refusal,d->count,d->failed_entry,d->flags,d->writable,d->readable,(unsigned long long)d->config,
                        (unsigned long long)d->path_length,(unsigned long long)d->path_capacity,d->path);
                    printf("STARTUP_MODE observation_only=%u queued_stop=%u empty_sequence=%u native_duration=%u spinner_only=%u active_entries=%u\n",d->reserved==3,d->reserved==4,d->reserved==5,d->reserved==6,d->reserved==7,s->entries);
                    printf("STARTUP_OWNER valid=%u thread=%u caller=%llx viewport=%llx vt=%llx renderer=%llx renderer_vt=%llx\n",
                        d->owner_valid,d->callback_thread,(unsigned long long)d->caller,(unsigned long long)d->viewport,
                        (unsigned long long)d->viewport_vt,(unsigned long long)d->renderer,(unsigned long long)d->renderer_vt);
                    for(unsigned i=0;i<d->count && i<5;++i)
                        printf("STARTUP_ENTRY index=%u type=%u start=%.9g duration=%.9g\n",i,d->types[i],d->starts[i],d->durations[i]);
                }
                last_state=s->status;fflush(NULL);
            }
            if(s->flow_dispatch_installed!=last_hook || s->flow_dispatch_error!=last_hook_error) {
                printf("STARTUP_DISPATCH installed=%u error=%u retired=%u active=%u\n",s->flow_dispatch_installed,s->flow_dispatch_error,s->flow_dispatch_retired,s->flow_dispatch_active);
                last_hook=s->flow_dispatch_installed;last_hook_error=s->flow_dispatch_error;fflush(NULL);
            }
            if(memcmp(&last_flow,&s->flow,sizeof(last_flow))) {
                StartupFlowDiagnostics *f=&s->flow;
                printf("STARTUP_FLOW stage=%u error=%u page=%llx thread=%u phase=%u ready=%u starts=%u continues=%u initial_setup=%u blocked=%u selected=%d heads=%x/%x\n",
                    f->stage,f->error,(unsigned long long)f->page,f->owner_thread,f->phase,f->ready,f->start_calls,f->continue_calls,
                    f->initial_setup,f->blocked,f->selected_index,f->head_match_mask,f->head_read_mask);
                if(f->error==7)for(unsigned k=0;k<3;k++) {
                    printf("STARTUP_FLOW_HEAD index=%u bytes=",k);
                    for(unsigned j=0;j<16;j++)printf("%02x",f->helper_heads[k][j]);puts("");
                }
                last_flow=*f;fflush(NULL);
            }
            if(s->stop_stage!=last_stop) {
                printf("STARTUP_STOP stage=%u video=%llx frames=%u\n",s->stop_stage,
                    (unsigned long long)s->diagnostic.stop_video,s->diagnostic.stop_frames);
                last_stop=s->stop_stage;fflush(NULL);
            }
            if(s->context_calls && s->context_valid!=last_context) {
                printf("STARTUP_CONTEXT valid=%u calls=%u thread=%u owner=%u active=%u domain=%llx current=%llx\n",
                    s->context_valid,s->context_calls,s->context_thread,s->context_owner,s->context_active,
                    (unsigned long long)s->context_domain,(unsigned long long)s->context_current);
                last_context=s->context_valid;fflush(NULL);
            }
            if(memcmp(&last_house,&s->house,sizeof(last_house))) {
                StartupHouseDiagnostics *h=&s->house;
                printf("STARTUP_HOUSE attempted=%u prepared=%u applied=%u error=%u step=%u service=%llx module=%llx control=%llx thread=%u gate=%u->%u released=%u selector=%u already_false=%u\n",
                    h->attempted,h->prepared,h->applied,h->error,h->step,(unsigned long long)h->service,
                    (unsigned long long)h->module,(unsigned long long)h->control,h->thread,h->gate_before,h->gate_after,
                    h->released,h->selector_ready,h->already_false);
                last_house=*h;fflush(NULL);
            }
            native_loading=s->flow.stage==3;
            ReleaseMutex(mutex);
        }
        if(native_loading) {puts("STARTUP_LOADING=native-continue-accepted");result=0;break;}
        StartupTitleState title;
        if(startup_title_probe(process,UINT64_C(0x140000000),&title) && title.page) {
            if(title.state!=last_title) {
                printf("STARTUP_TITLE state=%u page=%llx active=%u ready=%u phase=%u options=%u known=%u command=%u command_known=%u selected=%d selected_known=%u\n",
                    title.state,(unsigned long long)title.page,title.active,title.press_flag,title.phase,title.menu_count,title.count_known,
                    title.first_command,title.command_known,title.selected_index,title.selected_known);
                last_title=title.state;fflush(NULL);
            }
            if(title.phase==3) {
                if(!loading_since)loading_since=now;
                if(now-loading_since>=500) {puts("STARTUP_LOADING=native-phase3");native_loading=1;result=0;break;}
            } else loading_since=0;

        } else loading_since=0;
        Sleep(30);
    }
    if(WaitForSingleObject(mutex,1000)==WAIT_OBJECT_0) {s->enabled=0;s->heartbeat=0;ReleaseMutex(mutex);}
    uint64_t retire=GetTickCount64();
    while(GetTickCount64()-retire<2000 && WaitForSingleObject(process,0)==WAIT_TIMEOUT) {
        int done=0;
        if(WaitForSingleObject(mutex,100)==WAIT_OBJECT_0) {done=(!s->hooked || s->restored) && (!s->flow_enabled || (s->flow_dispatch_retired && !s->flow_dispatch_active));ReleaseMutex(mutex);}
        if(done)break;Sleep(10);
    }
    printf("STARTUP_RETIRED restored=%u error=%u flow_dispatch_retired=%u flow_error=%u flow_active=%u pending=%u\n",
        s->restored,s->error,s->flow_dispatch_retired,s->flow_dispatch_error,s->flow_dispatch_active,s->flow_dispatch_pending);fflush(NULL);
    if(s->house.attempted || s->house.prepared || s->house.error) {
        StartupHouseDiagnostics *h=&s->house;
        printf("STARTUP_HOUSE_FINAL prepared=%u applied=%u error=%u module=%llx gate=%u->%u released=%u selector=%u already_false=%u\n",
            h->prepared,h->applied,h->error,(unsigned long long)h->module,h->gate_before,h->gate_after,
            h->released,h->selector_ready,h->already_false);fflush(NULL);
    }
    /* Keep the ORIGINAL verified process handle beyond startup hook retirement.
     * This read-only observation catches exits occurring during native loading;
     * do not re-open by PID after a fast exit or reuse. */
    uint64_t observing=GetTickCount64();DWORD wait=WaitForSingleObject(process,0);
    WCHAR observe_option[64];
    int observe_exit=GetEnvironmentVariableW(L"FH6MP_STARTUP_RESEARCH",observe_option,64)==30 &&
        !lstrcmpW(observe_option,L"native-intro-research-20261107");
    if(observe_exit && native_loading && wait==WAIT_TIMEOUT) {
        puts("STARTUP_EXIT_OBSERVING access=existing-handle timeout_ms=90000");fflush(NULL);
        do {wait=WaitForSingleObject(process,250);}
        while(wait==WAIT_TIMEOUT && GetTickCount64()-observing<90000);
    }
    if(wait==WAIT_OBJECT_0) {
        DWORD exit_code=0;
        if(GetExitCodeProcess(process,&exit_code))
            printf("STARTUP_EXIT code=0x%08lx elapsed_ms=%llu\n",(unsigned long)exit_code,
                (unsigned long long)(GetTickCount64()-began));
        else printf("STARTUP_EXIT diagnostic_error=%lu\n",(unsigned long)GetLastError());
        result=1;
    } else if(observe_exit && native_loading)printf("STARTUP_EXIT_NOT_OBSERVED elapsed_ms=%llu\n",
        (unsigned long long)(GetTickCount64()-observing));
    fflush(NULL);
    UnmapViewOfFile(s);CloseHandle(mapping);CloseHandle(mutex);CloseHandle(process);return result;
}
