#pragma once
/* Shared native session, cancellation, integrity, and lease helpers. */
/* Continuous keyboard controller using the verified player physics hook. */
#include "native/movement_support.h"
#include "native/air_control.h"
#include "native/integrity_guard.h"

static volatile LONG stop_requested;
static BOOL target_exited;
static IntegrityGuard active_guard;
static BOOL note_target_exit(Experiment *e)
{
    DWORD code=STILL_ACTIVE;
    if (!GetExitCodeProcess(e->process,&code) || code==STILL_ACTIVE) return FALSE;
    if(!target_exited) { printf("AIRBREAK_GAME_EXIT windows_exit_code=0x%08lx process_allocations_gone=yes restoration=not-applicable\n",code); fflush(NULL); }
    target_exited=TRUE; e->allocation=0; e->installed=FALSE;
    return TRUE;
}
/* Retain the handle after cleanup: an immediate alive check missed the last
 * game's delayed exit. This observes only; it never modifies the target. */
static BOOL observe_after_cleanup(Experiment *e, DWORD duration)
{
    ULONGLONG start=GetTickCount64();
    while (GetTickCount64()-start<duration) {
        DWORD code;
        if (!GetExitCodeProcess(e->process,&code)) {
            printf("POST_CLEANUP_QUERY_FAILED error=%lu\n",GetLastError());
            return FALSE;
        }
        if (code!=STILL_ACTIVE) { note_target_exit(e); return FALSE; }
        Sleep(20);
    }
    DWORD code;
    if (!GetExitCodeProcess(e->process,&code)) return FALSE;
    if (code!=STILL_ACTIVE) { note_target_exit(e); return FALSE; }
    return TRUE;
}
static BOOL WINAPI stop_handler(DWORD event)
{
    if (event==CTRL_C_EVENT || event==CTRL_BREAK_EVENT || event==CTRL_CLOSE_EVENT) {
        InterlockedExchange(&stop_requested,1); return TRUE;
    }
    return FALSE;
}
static BOOL key(int vk) { return (GetAsyncKeyState(vk)&0x8000)!=0; }
static BOOL foreground(DWORD pid)
{
    DWORD current=0; GetWindowThreadProcessId(GetForegroundWindow(),&current); return current==pid;
}
static BOOL connect_game(Experiment *e, Player *player)
{
    memset(e,0,sizeof(*e));
    PROCESSENTRY32W item; item.dwSize=sizeof(item);
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if (snap==INVALID_HANDLE_VALUE) return FALSE;
    if (Process32FirstW(snap,&item)) do {
        if (!lstrcmpiW(item.szExeFile,L"forzahorizon6.exe")) {
            if (e->pid) { CloseHandle(snap); return FALSE; }
            e->pid=item.th32ProcessID;
        }
    } while (Process32NextW(snap,&item));
    CloseHandle(snap);
    if (!e->pid) return FALSE;
    MODULEENTRY32W module; module.dwSize=sizeof(module);
    snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,e->pid);
    if (snap==INVALID_HANDLE_VALUE) return FALSE;
    BOOL found=FALSE;
    if (Module32FirstW(snap,&module)) do {
        if (!lstrcmpiW(module.szModule,L"forzahorizon6.exe")) { found=TRUE; break; }
    } while (Module32NextW(snap,&module));
    CloseHandle(snap);
    BYTE digest[32];
    if (!found || !hash_file(module.szExePath,digest) || memcmp(digest,expected_digest,32)) return FALSE;
    e->process=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_INFORMATION|PROCESS_VM_READ|PROCESS_VM_WRITE|PROCESS_VM_OPERATION,FALSE,e->pid);
    if (!e->process) return FALSE;
    ULONG_PTR base=(ULONG_PTR)module.modBaseAddr; BOOL debugged=FALSE;
    BOOL ok=known_header(e->process,base) && CheckRemoteDebuggerPresent(e->process,&debugged) && !debugged &&
        equal_memory(e->process,base+0x31cf327,original_instruction,5) && find_player(e->process,base,player);
    if (!ok) { CloseHandle(e->process); e->process=NULL; return FALSE; }
    e->site=base+0x31cf327; e->setter=base+0x31d7280; e->interface_vtable=base+0x6c4b5f0;
    /* Verify every new native entry through its live vtable slot and prefix. */
    const ULONG_PTR offsets[]={0x590,0x5a8,0x5d8,0x600};
    const ULONG_PTR entries[]={0x31d7280,0x31d7ce0,0x3182b20,0x31d7110};
    static const BYTE prefixes[4][13]={
        {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x0f,0x10,0x0a},
        {0x0f,0x10,0x02,0x0f,0x28,0xd0,0x0f,0x59,0xd2},
        {0x0f,0x28,0x02,0x0f,0x11,0x81,0xc0,0xfa,0xff,0xff},
        {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57}};
    const unsigned sizes[]={13,9,10,11};
    for (unsigned i=0;i<4;i++) {
        ULONG_PTR actual=0;
        if (!read_pointer(e->process,e->interface_vtable+offsets[i],&actual) || actual!=base+entries[i] ||
            !equal_memory(e->process,actual,prefixes[i],sizes[i])) ok=FALSE;
    }
    if (!ok) { CloseHandle(e->process); e->process=NULL; }
    return ok;
}
static BOOL put_control(Experiment *e, unsigned offset, const void *value, SIZE_T size)
{ return write_exact(e->process,e->allocation+offset,value,size); }
static BOOL restore_guarded_code(Experiment *e, IntegrityGuard *guard)
{
    if (!guard->installed) return TRUE;
    if (note_target_exit(e)) { guard->installed=FALSE; return TRUE; }
    /* Retain the allocation for thread/IP checks until the callback is back. */
    for (unsigned attempt=0;e->installed && attempt<30;attempt++) {
        if (patch(e,FALSE,NULL)) break;
        Sleep(10);
    }
    if (e->installed) { puts("GUARD_RESTORE_BLOCKED: original hook instructions are not yet restored."); return FALSE; }
    return exchange_integrity_guard(e,guard,FALSE);
}
static BOOL refresh_integrity_window(Experiment *e, IntegrityGuard *guard)
{
    const LONG disabled=0;
    if (!put_control(e,AIR_ENABLED,&disabled,4) || !restore_guarded_code(e,guard)) return FALSE;
    puts("INTEGRITY_WINDOW_BEGIN original_code=yes original_callback=yes"); fflush(NULL);
    ULONGLONG deadline=GetTickCount64()+1000;
    while (GetTickCount64()<deadline) {
        Sleep(20);
        if (note_target_exit(e)) return FALSE;
    }
    if (!exchange_integrity_guard(e,guard,TRUE)) return FALSE;
    if (!patch(e,TRUE,NULL)) return FALSE;
    puts("INTEGRITY_WINDOW_END hook_reapplied=yes movement_disabled=yes"); fflush(NULL);
    return TRUE;
}
static BOOL end_airbreak(Experiment *e, const char *reason)
{
    if (note_target_exit(e)) { active_guard.installed=FALSE; return TRUE; }
    if (!e->allocation) return TRUE;
    LONG disabled=0; BOOL disabled_ok=put_control(e,AIR_ENABLED,&disabled,4);
    if (!disabled_ok && note_target_exit(e)) { active_guard.installed=FALSE; return TRUE; }
    ULONGLONG frames=0; read_exact(e->process,e->allocation+AIR_FRAMES,&frames,8);
    BOOL restored=restore_guarded_code(e,&active_guard) && remove_hook(e);
    if (!restored && note_target_exit(e)) return TRUE;
    printf("AIRBREAK_OFF reason=%s frames=%llu original_restored=%s allocation_released=%s disable_write=%s callback_restored=%s\n",
        reason,frames,restored ? "yes" : "NO",e->allocation ? "NO" : "yes",disabled_ok ? "yes" : "NO",active_guard.installed ? "NO" : "yes"); fflush(NULL);
    return restored;
}
static BOOL begin_airbreak(Experiment *e, Player *player, float target[4], float forward[2], float basis[12], uint64_t frequency)
{
    Player latest;
    if (!find_player(e->process,player->base,&latest)) { puts("AIRBREAK_REFUSED: local car unavailable."); return FALSE; }
    float speed2=latest.velocity[0]*latest.velocity[0]+latest.velocity[1]*latest.velocity[1]+latest.velocity[2]*latest.velocity[2];
    if (speed2>=0.25f) { puts("AIRBREAK_REFUSED: brake to a complete stop before enabling."); return FALSE; }
    *player=latest; e->receiver=latest.physics-0x570;
    if (!read_exact(e->process,e->receiver+0x40,target,16) || !read_exact(e->process,e->receiver+0x80,basis,48)) return FALSE;
    for (unsigned i=0;i<3;i++) {
        float *axis=basis+4*i, norm=axis[0]*axis[0]+axis[1]*axis[1]+axis[2]*axis[2];
        if (!isfinite(norm) || norm<0.9f || norm>1.1f) { puts("AIRBREAK_REFUSED: orientation basis is invalid."); return FALSE; }
    }
    float length=sqrtf(basis[8]*basis[8]+basis[10]*basis[10]);
    if (length<0.5f) { puts("AIRBREAK_REFUSED: park on a flatter surface."); return FALSE; }
    forward[0]=basis[8]/length; forward[1]=basis[10]/length;
    if (!prepare_integrity_guard(e,player->base,&active_guard)) { puts("AIRBREAK_REFUSED: integrity callback/build does not match the validated reference."); return FALSE; }
    if (!allocate_hook(e)) { end_airbreak(e,"allocation-failed"); return FALSE; }
    const LONG one=1, zero=0;
    uint64_t lease=air_read_tsc()+frequency*2;
    ULONG_PTR base=player->base, linear=base+0x31d7ce0, angular=base+0x3182b20, orientation=base+0x31d7110;
    BOOL ok=put_control(e,AIR_MODE,&one,4) && put_control(e,AIR_TARGET,target,16) &&
        put_control(e,AIR_BASIS,basis,48) && put_control(e,AIR_COMMAND_BASIS,basis,48) && put_control(e,AIR_LINEAR_SETTER,&linear,8) &&
        put_control(e,AIR_ANGULAR_SETTER,&angular,8) && put_control(e,AIR_ORIENTATION_SETTER,&orientation,8) &&
        put_control(e,AIR_DEADLINE,&lease,8) && put_control(e,AIR_EXPIRED,&zero,4);
    if (ok) { ok=exchange_integrity_guard(e,&active_guard,TRUE); if (ok) Sleep(300); }
    if (ok) ok=patch(e,TRUE,player);
    if (ok) ok=put_control(e,AIR_ENABLED,&one,4);
    if (!ok) { end_airbreak(e,"enable-failed"); return FALSE; }
    printf("AIRBREAK_ON position=(%.3f,%.3f,%.3f) W/S forward/back A/D strafe Q/E turn Shift up Ctrl down -/= speed; F8 off, F9 exit.\n",target[0],target[1],target[2]); fflush(NULL);
    return TRUE;
}
static uint64_t calibrate_tsc(void)
{
    if (!air_invariant_tsc()) return 0;
    LARGE_INTEGER frequency,a,b;
    if (!QueryPerformanceFrequency(&frequency) || !QueryPerformanceCounter(&a)) return 0;
    uint64_t first=air_read_tsc(); Sleep(60); uint64_t last=air_read_tsc();
    if (!QueryPerformanceCounter(&b) || b.QuadPart<=a.QuadPart) return 0;
    double ticks=(double)(last-first)*(double)frequency.QuadPart/(double)(b.QuadPart-a.QuadPart);
    if (ticks<1000000 || ticks>20000000000.0) return 0;
    return (uint64_t)ticks;
}

static BOOL resume_air_after_window(Experiment *e, uint64_t frequency)
{
    const LONG one=1,zero=0;
    uint64_t lease=air_read_tsc()+frequency*2;
    return put_control(e,AIR_DEADLINE,&lease,8) &&
        put_control(e,AIR_EXPIRED,&zero,4) && put_control(e,AIR_ENABLED,&one,4);
}
