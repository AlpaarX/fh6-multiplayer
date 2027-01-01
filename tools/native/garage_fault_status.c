/* Read-only status for the targeted in-game first-chance AV observation.
 * Never injects, installs handlers, repairs a context, or changes the game.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"
#include "accounts/garage_fault.h"

static DWORD target(void)
{
    DWORD pid=0;HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE)return 0;
    PROCESSENTRY32W item={.dwSize=sizeof(item)};
    if(Process32FirstW(snapshot,&item))do {
        if(lstrcmpiW(item.szExeFile,L"forzahorizon6.exe"))continue;
        HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,item.th32ProcessID);
        WCHAR path[2048]={0};DWORD length=sizeof(path)/sizeof(*path);BYTE digest[32];
        BOOL verified=process && QueryFullProcessImageNameW(process,0,path,&length);
        if(verified) {
            const WCHAR *base=wcsrchr(path,L'\\');base=base ? base+1:path;
            verified=!lstrcmpiW(base,L"forzahorizon6.exe") && hash_file(path,digest) &&
                     !memcmp(digest,expected_digest,sizeof(digest)) && WaitForSingleObject(process,0)==WAIT_TIMEOUT;
        }
        if(process)CloseHandle(process);
        if(verified) { if(pid) { pid=0;break; }pid=item.th32ProcessID; }
    }while(Process32NextW(snapshot,&item));
    CloseHandle(snapshot);return pid;
}

void entry(void)
{
    DWORD pid=target();
    if(!pid) { puts("GARAGE_FAULT target_verified=no reason=missing-or-ambiguous-game");fflush(NULL);ExitProcess(2); }
    WCHAR name[96];garage_fault_name(pid,name);
    HANDLE mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    if(!mapping) { printf("GARAGE_FAULT target_verified=yes pid=%lu mapping=absent\n",(unsigned long)pid);fflush(NULL);ExitProcess(0); }
    const GarageFaultShared *view=MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(*view));
    if(!view) { CloseHandle(mapping);puts("GARAGE_FAULT mapping=unreadable");fflush(NULL);ExitProcess(2); }
    BOOL valid=view->magic==GARAGE_FAULT_MAGIC && view->version==GARAGE_FAULT_VERSION &&
               view->bytes==sizeof(*view) && view->process_id==pid;
    if(!valid) {
        UnmapViewOfFile(view);CloseHandle(mapping);puts("GARAGE_FAULT mapping=foreign-or-invalid");fflush(NULL);ExitProcess(2);
    }
    /* Aligned volatile LONG loads are atomic on Windows x64. Do not use
     * InterlockedCompareExchange on FILE_MAP_READ: it requires write access.
     * The producer publishes once and never mutates a completed snapshot. */
    LONG state=view->state;MemoryBarrier();
    if(state!=2) {
        printf("GARAGE_FAULT target_verified=yes pid=%lu state=%ld snapshot=incomplete\n",(unsigned long)pid,state);
        UnmapViewOfFile(view);CloseHandle(mapping);fflush(NULL);ExitProcess(0);
    }
    GarageFaultShared copy;memcpy(&copy,view,sizeof(copy));MemoryBarrier();LONG after=view->state;
    UnmapViewOfFile(view);CloseHandle(mapping);
    if(after!=2 || copy.state!=2 || copy.candidate_count>GARAGE_FAULT_STACK_WORDS ||
       copy.stack_words>GARAGE_FAULT_STACK_WORDS || copy.image_base>UINT64_MAX-GARAGE_FAULT_RVA ||
       copy.exception_address!=copy.image_base+GARAGE_FAULT_RVA) {
        puts("GARAGE_FAULT snapshot=unstable-or-invalid");fflush(NULL);ExitProcess(2);
    }
    printf("GARAGE_FAULT target_verified=yes pid=%lu state=complete thread=%u fault_rva=0x%x fault_address=0x%llx operation=%u null_mask=0x%x rip_rva=0x%llx flags=0x%llx\n",
           (unsigned long)pid,copy.thread_id,GARAGE_FAULT_RVA,(unsigned long long)copy.fault_address,
           copy.operation,copy.null_mask,(unsigned long long)(copy.rip-copy.image_base),(unsigned long long)copy.flags);
    static const char *names[GARAGE_FAULT_REGISTERS]={
        "rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi","r8","r9","r10","r11","r12","r13","r14","r15"};
    for(unsigned i=0;i<GARAGE_FAULT_REGISTERS;i++)
        printf("GARAGE_FAULT_REGISTER name=%s value=0x%llx null=%s\n",names[i],
               (unsigned long long)copy.registers[i],copy.null_mask&(1u<<i) ? "yes":"no");
    printf("GARAGE_FAULT_STACK first_return=0x%llx first_return_rva=0x%x words_read=%u read_error=%u candidates=%u\n",
           (unsigned long long)copy.first_return,copy.first_return_rva,copy.stack_words,copy.stack_read_error,copy.candidate_count);
    for(unsigned i=0;i<copy.candidate_count;i++) {
        const GarageFaultCandidate *candidate=&copy.candidates[i];
        if(candidate->stack_offset>=GARAGE_FAULT_STACK_WORDS*8 || candidate->stack_offset%8 ||
           candidate->game_rva>=GARAGE_FAULT_IMAGE_BYTES) {
            puts("GARAGE_FAULT snapshot=invalid-stack-candidate");fflush(NULL);ExitProcess(2);
        }
        printf("GARAGE_FAULT_STACK_CANDIDATE offset=0x%x game_rva=0x%x\n",candidate->stack_offset,candidate->game_rva);
    }
    fflush(NULL);ExitProcess(0);
}
