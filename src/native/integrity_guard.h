#pragma once
/* Build-specific, temporary implementation of the callback substitution
 * described in ForzaLuna EnsureCrcBypass (pinned source in forzaluna-findings).
 * A continuous standalone swap failed. The airbreak controller must restore
 * original code/callback for its periodic clean windows and on cleanup.
 * Never restore this callback before the code.
 */
typedef struct {
    ULONG_PTR address, original, replacement;
    BOOL installed;
} IntegrityGuard;

static BOOL prepare_integrity_guard(Experiment *e, ULONG_PTR base, IntegrityGuard *guard)
{
    static const BYTE anchor[27]={0x48,0x8b,0xd9,0x48,0x8d,0x05,0x04,0x05,0xd9,0x01,
        0x48,0x89,0x01,0xe8,0x44,0xb8,0x01,0x00,0x48,0x8b,0xcb,0x48,0x83,0xc4,0x20,0x5b,0xe9};
    static const BYTE return_only[]={0xc2,0,0};
    memset(guard,0,sizeof(*guard));
    if (!equal_memory(e->process,base+0x53e57f2,anchor,sizeof(anchor)) ||
        !equal_memory(e->process,base+0x42ea40,return_only,sizeof(return_only))) return FALSE;
    int32_t displacement; memcpy(&displacement,anchor+6,4);
    guard->address=base+0x53e57f2+10+displacement+0x30;
    guard->original=base+0x53fda10;
    guard->replacement=base+0x42ea40;
    return guard->address==base+0x7175d30 && equal_memory(e->process,guard->address,&guard->original,8);
}
static BOOL exchange_integrity_guard(Experiment *e, IntegrityGuard *guard, BOOL install)
{
    Paused *threads=HeapAlloc(GetProcessHeap(),0,sizeof(Paused)*MAX_THREADS); unsigned count=0;
    if (!threads) return FALSE;
    if (!pause_all(e,threads,&count)) { HeapFree(GetProcessHeap(),0,threads); return FALSE; }
    ULONG_PTR expected=install ? guard->original : guard->replacement;
    ULONG_PTR replacement=install ? guard->replacement : guard->original;
    BOOL ok=equal_memory(e->process,guard->address,&expected,8);
    DWORD old=0,ignored=0;
    if (ok) ok=VirtualProtectEx(e->process,(void *)guard->address,8,PAGE_READWRITE,&old);
    if (ok) {
        ok=write_exact(e->process,guard->address,&replacement,8) && equal_memory(e->process,guard->address,&replacement,8);
        if (ok) guard->installed=install;
        else {
            BOOL rollback=write_exact(e->process,guard->address,&expected,8) && equal_memory(e->process,guard->address,&expected,8);
            printf("GUARD_WRITE_FAILED rollback=%s\n",rollback ? "verified" : "FAILED");
        }
        if (!VirtualProtectEx(e->process,(void *)guard->address,8,old,&ignored)) ok=FALSE;
    }
    BOOL resumed=resume_all(threads,count); HeapFree(GetProcessHeap(),0,threads);
    printf("GUARD_POINTER operation=%s result=%s address=0x%llx\n",install ? "install" : "restore",ok && resumed ? "verified" : "FAILED",(ULONGLONG)guard->address); fflush(NULL);
    return ok && resumed;
}
