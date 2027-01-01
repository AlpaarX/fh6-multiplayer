#pragma once
/* Shared player validation, thread quiescence, and hook allocation/restoration. */
/* Build-specific Solo movement experiment. Default mode is read-only.
 * No debugger, remote game thread, CRC bypass, or persistent patches.
 */
#include "native/process_support.h"
#include <stdint.h>
#include <stdlib.h>
#include "build/move_hook.h"

enum { MAX_THREADS = 1024 };
static const BYTE original_instruction[5] = {0xf3,0x0f,0x10,0x4f,0x24};
static BOOL user_stop;
typedef struct { HANDLE handle; DWORD tid; } Paused;
typedef struct {
    HANDLE process;
    DWORD pid;
    ULONG_PTR site, allocation, receiver, interface_vtable, setter;
    BYTE jump[5];
    BOOL installed;
    float delta[4];
    void *module_route_context;
} Experiment;
typedef struct {
    ULONG_PTR base, controller, shared, owner, physics;
    float position[3], velocity[3];
} Player;

static BOOL write_exact(HANDLE p, ULONG_PTR a, const void *data, SIZE_T n)
{
    SIZE_T done = 0;
    return WriteProcessMemory(p,(void *)a,data,n,&done) && done==n;
}
static BOOL equal_memory(HANDLE p, ULONG_PTR a, const void *expected, SIZE_T n)
{
    BYTE buffer[512];
    return n<=sizeof(buffer) && read_exact(p,a,buffer,n) && !memcmp(buffer,expected,n);
}
static BOOL find_player(HANDLE process, ULONG_PTR base, Player *out)
{
    ULONG_PTR root,table,slots,vt; DWORD slot; float cached[3];
    memset(out,0,sizeof(*out)); out->base=base;
    return read_pointer(process,base+0xa882a18,&root) &&
        read_pointer(process,root+8,&table) && read_pointer(process,table+0xe8,&slots) &&
        read_exact(process,base+0xaaf8328,&slot,4) && slot<1024 &&
        find_car_controller(process,base,slots,slot,&out->controller) &&
        read_pointer(process,out->controller+0xf0,&out->shared) &&
        read_pointer(process,out->shared+0x28,&out->owner) &&
        read_pointer(process,out->owner,&vt) && vt==base+0x64a3d38 &&
        read_pointer(process,out->owner+0x7740,&out->physics) &&
        read_pointer(process,out->physics,&vt) && vt==base+0x6c4b5f0 &&
        read_pointer(process,out->physics-0x570,&vt) && vt==base+0x6c4b4c8 &&
        read_vehicle_position(process,base,out->owner,cached) &&
        read_physics_position(process,base,out->owner,out->position) &&
        read_xyz(process,out->physics-0x550,out->velocity);
}
static BOOL same_player(HANDLE p, const Player *expected)
{
    Player now;
    return find_player(p,expected->base,&now) && now.owner==expected->owner &&
        now.physics==expected->physics && now.controller==expected->controller &&
        now.shared==expected->shared;
}

static BOOL resume_all(Paused *threads, unsigned count)
{
    BOOL ok=TRUE;
    while (count) {
        Paused *t=&threads[--count];
        if (ResumeThread(t->handle)==(DWORD)-1) { printf("RESUME_FAILED tid=%lu error=%lu\n",t->tid,GetLastError()); ok=FALSE; }
        CloseHandle(t->handle);
    }
    return ok;
}
static BOOL pause_all(Experiment *e, Paused *threads, unsigned *count)
{
    *count=0;
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
    if (snap==INVALID_HANDLE_VALUE) return FALSE;
    THREADENTRY32 item; item.dwSize=sizeof(item); BOOL ok=TRUE;
    if (!Thread32First(snap,&item)) ok=FALSE;
    else do {
        if (item.th32OwnerProcessID!=e->pid || item.th32ThreadID==GetCurrentThreadId()) continue;
        if (*count==MAX_THREADS) { ok=FALSE; break; }
        HANDLE t=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,item.th32ThreadID);
        if (!t) { ok=FALSE; break; }
        if (SuspendThread(t)==(DWORD)-1) { CloseHandle(t); ok=FALSE; break; }
        threads[*count]=(Paused){t,item.th32ThreadID}; ++*count;
    } while (Thread32Next(snap,&item));
    CloseHandle(snap);
    if (!ok) { resume_all(threads,*count); *count=0; return FALSE; }
    /* A second snapshot refuses a changing thread set instead of racing it. */
    snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
    if (snap==INVALID_HANDLE_VALUE) ok=FALSE;
    else {
        item.dwSize=sizeof(item);
        if (!Thread32First(snap,&item)) ok=FALSE;
        else do {
            if (item.th32OwnerProcessID!=e->pid || item.th32ThreadID==GetCurrentThreadId()) continue;
            BOOL found=FALSE;
            for (unsigned i=0;i<*count;i++) if (threads[i].tid==item.th32ThreadID) found=TRUE;
            if (!found) { ok=FALSE; break; }
        } while (Thread32Next(snap,&item));
        CloseHandle(snap);
    }
    for (unsigned i=0;ok && i<*count;i++) {
        CONTEXT ctx; memset(&ctx,0,sizeof(ctx)); ctx.ContextFlags=CONTEXT_CONTROL;
        if (!GetThreadContext(threads[i].handle,&ctx)) { ok=FALSE; break; }
        if ((ctx.Rip>=e->site && ctx.Rip<e->site+5) ||
            (ctx.Rip>=e->allocation && ctx.Rip<e->allocation+4096)) ok=FALSE;
    }
    LONG active=0;
    if (ok && (!read_exact(e->process,e->allocation+MOVE_ACTIVE,&active,4) || active)) ok=FALSE;
    if (!ok) { resume_all(threads,*count); *count=0; }
    return ok;
}
static BOOL patch(Experiment *e, BOOL install, const Player *player)
{
    Paused *threads=HeapAlloc(GetProcessHeap(),0,sizeof(Paused)*MAX_THREADS); unsigned count=0;
    if (!threads) return FALSE;
    if (!pause_all(e,threads,&count)) { HeapFree(GetProcessHeap(),0,threads); return FALSE; }
    const BYTE *expected=install ? original_instruction : e->jump;
    const BYTE *replacement=install ? e->jump : original_instruction;
    BOOL ok=equal_memory(e->process,e->site,expected,5);
    if (ok && player) ok=same_player(e->process,player);
    DWORD old=0,ignored;
    if (ok) ok=VirtualProtectEx(e->process,(void *)e->site,5,PAGE_EXECUTE_READWRITE,&old);
    if (ok) {
        ok=write_exact(e->process,e->site,replacement,5) &&
            equal_memory(e->process,e->site,replacement,5) &&
            FlushInstructionCache(e->process,(void *)e->site,5);
        if (!ok) {
            BOOL restored=write_exact(e->process,e->site,expected,5) &&
                equal_memory(e->process,e->site,expected,5) && FlushInstructionCache(e->process,(void *)e->site,5);
            printf("PATCH_FAILED rollback=%s error=%lu\n",restored ? "verified" : "FAILED",GetLastError());
        } else e->installed=install;
        if (!VirtualProtectEx(e->process,(void *)e->site,5,old,&ignored)) ok=FALSE;
    }
    BOOL resumed=resume_all(threads,count);
    HeapFree(GetProcessHeap(),0,threads);
    return resumed && ok;
}
static BOOL allocate_hook(Experiment *e)
{
    /* Reserve close enough for an E9 rel32. Pages are RW while being built. */
    ULONG_PTR aligned=e->site & ~(ULONG_PTR)0xffff;
    for (ULONG_PTR distance=0x10000;distance<0x70000000 && !e->allocation;distance+=0x10000) {
        ULONG_PTR candidates[2]={aligned-distance,aligned+distance};
        for (unsigned i=0;i<2 && !e->allocation;i++) {
            if (candidates[i]<0x10000) continue;
            e->allocation=(ULONG_PTR)VirtualAllocEx(e->process,(void *)candidates[i],8192,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        }
    }
    if (!e->allocation) return FALSE;
    static BYTE bytes[sizeof(move_hook_bytes)]; memcpy(bytes,move_hook_bytes,sizeof(bytes));
    ULONG_PTR resume=e->site+5;
    memcpy(bytes+MOVE_RESUME,&resume,8); memcpy(bytes+MOVE_SETTER,&e->setter,8);
    memcpy(bytes+MOVE_INTERFACE_VTABLE,&e->interface_vtable,8); memcpy(bytes+MOVE_RECEIVER,&e->receiver,8);
    memcpy(bytes+MOVE_DELTA,e->delta,16);
    DWORD old;
    if (!write_exact(e->process,e->allocation,bytes,sizeof(bytes)) ||
        !VirtualProtectEx(e->process,(void *)e->allocation,4096,PAGE_EXECUTE_READ,&old) ||
        !FlushInstructionCache(e->process,(void *)e->allocation,4096)) return FALSE;
    int64_t relative=(int64_t)e->allocation-(int64_t)(e->site+5);
    if (relative<INT32_MIN || relative>INT32_MAX) return FALSE;
    int32_t rel=(int32_t)relative; e->jump[0]=0xe9; memcpy(e->jump+1,&rel,4);
    return TRUE;
}
static BOOL remove_hook(Experiment *e)
{
    if (e->installed) {
        LONG idle=0; write_exact(e->process,e->allocation+MOVE_STATE,&idle,4);
        for (unsigned i=0;i<30 && e->installed;i++) {
            if (patch(e,FALSE,NULL)) break;
            Sleep(10);
        }
    }
    if (e->installed) { puts("RESTORE_FAILED: hook remains allocated; do not close game/tool blindly."); return FALSE; }
    if (e->allocation && !VirtualFreeEx(e->process,(void *)e->allocation,0,MEM_RELEASE)) return FALSE;
    e->allocation=0;
    return equal_memory(e->process,e->site,original_instruction,5);
}

