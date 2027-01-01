#pragma once
/* One targeted first-chance AV observation. Not a repair or general crash dump.
 * Call garage_fault_init only AFTER the supported-image identity guard passes.
 * Mapping and handler stay pinned for the lifetime of this resident DLL/game;
 * worker retirement must not unregister, unmap, or close them.
 */
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <wchar.h>
#include <string.h>

enum {
    GARAGE_FAULT_MAGIC=0x47464631,GARAGE_FAULT_VERSION=1,
    GARAGE_FAULT_RVA=0x3C85F20,GARAGE_FAULT_IMAGE_BYTES=0xB3C0000,
    GARAGE_FAULT_STACK_WORDS=64,GARAGE_FAULT_BYTES=736
};
enum {
    GARAGE_FAULT_RAX,GARAGE_FAULT_RCX,GARAGE_FAULT_RDX,GARAGE_FAULT_RBX,
    GARAGE_FAULT_RSP,GARAGE_FAULT_RBP,GARAGE_FAULT_RSI,GARAGE_FAULT_RDI,
    GARAGE_FAULT_R8,GARAGE_FAULT_R9,GARAGE_FAULT_R10,GARAGE_FAULT_R11,
    GARAGE_FAULT_R12,GARAGE_FAULT_R13,GARAGE_FAULT_R14,GARAGE_FAULT_R15,
    GARAGE_FAULT_REGISTERS
};
typedef struct { uint32_t stack_offset,game_rva; } GarageFaultCandidate;
typedef struct {
    uint32_t magic,version,bytes,process_id;
    volatile LONG state; /* 0 armed -> 1 writing -> 2 complete, never reset */
    uint32_t thread_id;
    uint64_t image_base,exception_address,fault_address;
    uint32_t operation,null_mask;
    uint64_t rip,flags,registers[GARAGE_FAULT_REGISTERS];
    uint64_t first_return;
    uint32_t first_return_rva,stack_words,stack_read_error,candidate_count;
    GarageFaultCandidate candidates[GARAGE_FAULT_STACK_WORDS];
} GarageFaultShared;
_Static_assert(sizeof(GarageFaultShared)==GARAGE_FAULT_BYTES,"garage fault mapping ABI");
_Static_assert(offsetof(GarageFaultShared,state)%sizeof(LONG)==0,"aligned fault state");

static void garage_fault_name(DWORD pid,WCHAR name[96])
{ swprintf(name,96,L"Local\\FH6MP.Garage.Fault.1.%lu",(unsigned long)pid); }

static struct {
    HANDLE mapping;GarageFaultShared *view;PVOID handler;uintptr_t image;
} garage_fault_resident;

static int garage_fault_game_address(uint64_t address)
{
    uint64_t base=garage_fault_resident.image;
    return address>=base && address-base<GARAGE_FAULT_IMAGE_BYTES;
}

static LONG CALLBACK garage_fault_exception(EXCEPTION_POINTERS *exception)
{
    GarageFaultShared *view=garage_fault_resident.view;
    if(!view || !exception || !exception->ExceptionRecord || !exception->ContextRecord ||
       exception->ExceptionRecord->ExceptionCode!=EXCEPTION_ACCESS_VIOLATION ||
       (uintptr_t)exception->ExceptionRecord->ExceptionAddress!=garage_fault_resident.image+GARAGE_FAULT_RVA ||
       exception->ExceptionRecord->NumberParameters<2 ||
       InterlockedCompareExchange(&view->state,1,0)!=0)return EXCEPTION_CONTINUE_SEARCH;

    /* Only fixed register/stack metadata is sampled. No allocation, explicit
     * locks, native-game calls, or context/exception writes occur here. */
    const CONTEXT *context=exception->ContextRecord;
    view->thread_id=GetCurrentThreadId();view->rip=context->Rip;view->flags=context->EFlags;
    view->exception_address=(uintptr_t)exception->ExceptionRecord->ExceptionAddress;
    view->fault_address=exception->ExceptionRecord->ExceptionInformation[1];
    view->operation=(uint32_t)exception->ExceptionRecord->ExceptionInformation[0];
    view->registers[GARAGE_FAULT_RAX]=context->Rax;view->registers[GARAGE_FAULT_RCX]=context->Rcx;
    view->registers[GARAGE_FAULT_RDX]=context->Rdx;view->registers[GARAGE_FAULT_RBX]=context->Rbx;
    view->registers[GARAGE_FAULT_RSP]=context->Rsp;view->registers[GARAGE_FAULT_RBP]=context->Rbp;
    view->registers[GARAGE_FAULT_RSI]=context->Rsi;view->registers[GARAGE_FAULT_RDI]=context->Rdi;
    view->registers[GARAGE_FAULT_R8]=context->R8;view->registers[GARAGE_FAULT_R9]=context->R9;
    view->registers[GARAGE_FAULT_R10]=context->R10;view->registers[GARAGE_FAULT_R11]=context->R11;
    view->registers[GARAGE_FAULT_R12]=context->R12;view->registers[GARAGE_FAULT_R13]=context->R13;
    view->registers[GARAGE_FAULT_R14]=context->R14;view->registers[GARAGE_FAULT_R15]=context->R15;
    for(unsigned i=0;i<GARAGE_FAULT_REGISTERS;i++)if(!view->registers[i])view->null_mask|=1u<<i;
    for(unsigned i=0;i<GARAGE_FAULT_STACK_WORDS;i++) {
        uint64_t word=0,at=context->Rsp+(uint64_t)i*8;SIZE_T got=0;
        if(at<context->Rsp) { view->stack_read_error=ERROR_INVALID_ADDRESS;break; }
        if(!ReadProcessMemory(GetCurrentProcess(),(const void *)(uintptr_t)at,&word,sizeof(word),&got) || got!=sizeof(word)) {
            view->stack_read_error=ERROR_PARTIAL_COPY;break;
        }
        ++view->stack_words;
        if(!i) {
            view->first_return=word;
            if(garage_fault_game_address(word))view->first_return_rva=(uint32_t)(word-garage_fault_resident.image);
        }
        if(garage_fault_game_address(word)) {
            GarageFaultCandidate *candidate=&view->candidates[view->candidate_count++];
            candidate->stack_offset=i*8;candidate->game_rva=(uint32_t)(word-garage_fault_resident.image);
        }
    }
    InterlockedExchange(&view->state,2);
    return EXCEPTION_CONTINUE_SEARCH;
}

static BOOL garage_fault_init(uintptr_t image)
{
    if(garage_fault_resident.handler)
        return garage_fault_resident.image==image && garage_fault_resident.mapping && garage_fault_resident.view;
    if(!image || image>UINTPTR_MAX-GARAGE_FAULT_IMAGE_BYTES)return FALSE;
    WCHAR name[96];DWORD pid=GetCurrentProcessId();garage_fault_name(pid,name);
    SetLastError(0);
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(GarageFaultShared),name);
    DWORD error=GetLastError();
    /* Even a structurally matching mapping from another resident DLL is
     * foreign. Only this exact DLL's initialized static state may reuse it. */
    if(!mapping || error==ERROR_ALREADY_EXISTS) { if(mapping)CloseHandle(mapping);return FALSE; }
    GarageFaultShared *view=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*view));
    if(!view) { CloseHandle(mapping);return FALSE; }
    memset(view,0,sizeof(*view));view->magic=GARAGE_FAULT_MAGIC;
    view->version=GARAGE_FAULT_VERSION;view->bytes=sizeof(*view);view->process_id=pid;view->image_base=image;
    garage_fault_resident.mapping=mapping;garage_fault_resident.view=view;garage_fault_resident.image=image;
    garage_fault_resident.handler=AddVectoredExceptionHandler(1,garage_fault_exception);
    if(!garage_fault_resident.handler) {
        garage_fault_resident.mapping=NULL;garage_fault_resident.view=NULL;garage_fault_resident.image=0;
        UnmapViewOfFile(view);CloseHandle(mapping);return FALSE;
    }
    /* Intentionally no worker-close/unregister API: the callback and mapping
     * must outlive every worker and remain valid until process exit. */
    return TRUE;
}
