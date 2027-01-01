#pragma once
#include "native_move_fixture.h"
/* Synthetic native callback fixture, excluded from production client. */
static void WINAPI test_linear(void *physics, const float *zero)
{ memcpy((BYTE *)physics-0x550,zero,16); }
static void WINAPI test_angular(void *physics, const float *zero)
{ memcpy((BYTE *)physics-0x540,zero,16); }
static void WINAPI test_orientation(void *physics, const float *basis)
{ memcpy((BYTE *)physics-0x4f0,basis,48); }
static DWORD WINAPI air_fixture_worker(void *unused)
{
    (void)unused;
    while (!InterlockedCompareExchange(&fixture_stop,0,0)) {
        float y; memcpy(&y,fixture_car+0x44,4); y-=0.1f; memcpy(fixture_car+0x44,&y,4);
        ((void (*)(void *))fixture_function)(fixture_car);
        Sleep(2);
    }
    return 0;
}
static int air_fixture(void)
{
    static const BYTE body[]={0x57,0x48,0x89,0xcf,0x48,0x83,0xec,0x20,
        0xf3,0x0f,0x10,0x4f,0x24,0x48,0x83,0xc4,0x20,0x5f,0xc3};
    fixture_function=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if (!fixture_function) return 1;
    memcpy(fixture_function,body,sizeof(body)); DWORD old;
    if (!VirtualProtect(fixture_function,4096,PAGE_EXECUTE_READ,&old)) return 1;
    const uint64_t identity=0x146c4b5f0;
    memcpy(fixture_car+0x570,&identity,8);
    float target[4]={10,20,30,-41.25f}; memcpy(fixture_car+0x40,target,16);
    Experiment e={.process=GetCurrentProcess(),.pid=GetCurrentProcessId(),
        .site=(ULONG_PTR)fixture_function+8,.receiver=(ULONG_PTR)fixture_car,
        .interface_vtable=identity,.setter=(ULONG_PTR)fixture_setter};
    HANDLE worker=CreateThread(NULL,0,air_fixture_worker,NULL,0,NULL);
    if (!worker) return 1;
    BOOL ok=allocate_hook(&e); const LONG one=1;
    ULONG_PTR *guard_slot=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if (!guard_slot) ok=FALSE;
    else {
        *guard_slot=0x11111111;
        if (!VirtualProtect(guard_slot,4096,PAGE_READONLY,&old)) ok=FALSE;
        active_guard=(IntegrityGuard){.address=(ULONG_PTR)guard_slot,.original=0x11111111,.replacement=0x22222222};
        if (ok) ok=exchange_integrity_guard(&e,&active_guard,TRUE);
    }
    uint64_t frequency=calibrate_tsc(),lease=air_read_tsc()+frequency*2;
    ULONG_PTR linear=(ULONG_PTR)test_linear,angular=(ULONG_PTR)test_angular,orientation=(ULONG_PTR)test_orientation;
    const float basis[12]={1,0,0,0, 0,1,0,0, 0,0,1,0};
    if (ok) ok=frequency && put_control(&e,AIR_MODE,&one,4) && put_control(&e,AIR_TARGET,target,16) &&
        put_control(&e,AIR_BASIS,basis,48) && put_control(&e,AIR_COMMAND_BASIS,basis,48) && put_control(&e,AIR_LINEAR_SETTER,&linear,8) &&
        put_control(&e,AIR_ANGULAR_SETTER,&angular,8) && put_control(&e,AIR_ORIENTATION_SETTER,&orientation,8) &&
        put_control(&e,AIR_DEADLINE,&lease,8) && patch(&e,TRUE,NULL) && put_control(&e,AIR_ENABLED,&one,4);
    Sleep(100);
    float after[4]={0}; ULONGLONG frames=0;
    if (ok) ok=read_exact(e.process,e.allocation+MOVE_AFTER,after,16) &&
        read_exact(e.process,e.allocation+AIR_FRAMES,&frames,8) && frames>5 && after[1]==20 && after[3]==-41.25f;
    printf("AIR_FIXTURE_HOVER=%s frames=%llu\n",ok ? "PASS" : "FAIL",frames);
    const float forward[2]={0,-1};
    air_integrate(target,forward,1,0,1,0.05f,8);
    LONG state=0;
    if (ok) ok=put_control(&e,MOVE_DELTA,target,16) && put_control(&e,MOVE_STATE,&one,4);
    ULONGLONG deadline=GetTickCount64()+500;
    while (ok && state!=3 && GetTickCount64()<deadline) { Sleep(2); ok=read_exact(e.process,e.allocation+MOVE_STATE,&state,4); }
    if (ok) ok=state==3 && read_exact(e.process,e.allocation+MOVE_AFTER,after,16) &&
        after[1]>20 && after[2]<30 && after[3]==-41.25f;
    printf("AIR_FIXTURE_CONTINUOUS_TARGET=%s y=%.3f z=%.3f\n",ok ? "PASS" : "FAIL",after[1],after[2]);
    float rotated_basis[12],rotated_forward[2]={0,1}; memcpy(rotated_basis,basis,48);
    air_rotate(rotated_basis,rotated_forward,-1,0.05f);
    state=0;
    if (ok) ok=put_control(&e,AIR_COMMAND_BASIS,rotated_basis,48) &&
        put_control(&e,MOVE_DELTA,target,16) && put_control(&e,MOVE_STATE,&one,4);
    deadline=GetTickCount64()+500;
    while (ok && state!=3 && GetTickCount64()<deadline) { Sleep(2); ok=read_exact(e.process,e.allocation+MOVE_STATE,&state,4); }
    BOOL rotated=ok && state==3 && !memcmp(fixture_car+0x80,rotated_basis,48);
    printf("AIR_FIXTURE_YAW_COMMAND=%s\n",rotated ? "PASS" : "FAIL"); ok=ok && rotated;
    BOOL refreshed=ok && refresh_integrity_window(&e,&active_guard);
    lease=air_read_tsc()+frequency*2;
    if (refreshed) refreshed=put_control(&e,AIR_DEADLINE,&lease,8) && put_control(&e,AIR_ENABLED,&one,4);
    Sleep(60);
    if (refreshed) refreshed=read_exact(e.process,e.allocation+MOVE_AFTER,after,16) && after[1]==target[1] && after[2]==target[2];
    printf("AIR_FIXTURE_CLEAN_WINDOW=%s\n",refreshed ? "PASS" : "FAIL"); ok=ok && refreshed;
    BOOL restored=end_airbreak(&e,"fixture-toggle-off");
    MEMORY_BASIC_INFORMATION info; memset(&info,0,sizeof(info));
    if (guard_slot) VirtualQuery(guard_slot,&info,sizeof(info));
    BOOL guard_restored=guard_slot && *guard_slot==0x11111111 && !active_guard.installed && info.Protect==PAGE_READONLY;
    printf("AIR_FIXTURE_GUARD_RESTORED=%s\n",guard_restored ? "PASS" : "FAIL");
    Sleep(60); float y; memcpy(&y,fixture_car+0x44,4);
    BOOL gravity_resumed=y<target[1]-0.2f;
    InterlockedExchange(&fixture_stop,1);
    BOOL survived=WaitForSingleObject(worker,2000)==WAIT_OBJECT_0; CloseHandle(worker);
    VirtualFree(fixture_function,0,MEM_RELEASE);
    if (guard_slot) VirtualFree(guard_slot,0,MEM_RELEASE);
    printf("AIR_FIXTURE_GRAVITY_RESUMES=%s WORKER_SURVIVED=%s\n",gravity_resumed ? "PASS" : "FAIL",survived ? "PASS" : "FAIL");
    printf("AIR_FIXTURE=%s\n",ok && restored && guard_restored && gravity_resumed && survived ? "PASS" : "FAIL"); fflush(NULL);
    return ok && restored && guard_restored && gravity_resumed && survived ? 0 : 1;
}
