#pragma once
/* Synthetic self-process movement fixture, excluded from production client. */
static volatile LONG fixture_stop, fixture_calls;
static BYTE *fixture_function;
static _Alignas(16) BYTE fixture_car[0x600];
static void WINAPI fixture_setter(void *physics, const float *target)
{
    memcpy((BYTE *)physics-0x530,target,16);
    memcpy((BYTE *)physics-0x520,target,16);
    InterlockedIncrement(&fixture_calls);
}
static DWORD WINAPI fixture_worker(void *unused)
{
    (void)unused;
    while (!InterlockedCompareExchange(&fixture_stop,0,0)) {
        ((void (*)(void *))fixture_function)(fixture_car);
        Sleep(1);
    }
    return 0;
}
static int fixture(void)
{
    static const BYTE body[]={0x57,0x48,0x89,0xcf,0x48,0x83,0xec,0x20,
        0xf3,0x0f,0x10,0x4f,0x24,0x48,0x83,0xc4,0x20,0x5f,0xc3};
    fixture_function=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if (!fixture_function) return 1;
    memcpy(fixture_function,body,sizeof(body)); DWORD old;
    if (!VirtualProtect(fixture_function,4096,PAGE_EXECUTE_READ,&old)) return 1;
    uint64_t vt=0x146c4b5f0; memcpy(fixture_car+0x570,&vt,8);
    float before[4]={10,20,30,-41.25f}; memcpy(fixture_car+0x40,before,16);
    Experiment e={.process=GetCurrentProcess(),.pid=GetCurrentProcessId(),
        .site=(ULONG_PTR)fixture_function+8,.receiver=(ULONG_PTR)fixture_car,
        .interface_vtable=vt,.setter=(ULONG_PTR)fixture_setter,.delta={1,0,0,0}};
    HANDLE worker=CreateThread(NULL,0,fixture_worker,NULL,0,NULL);
    if (!worker) return 1;
    BOOL ok=allocate_hook(&e);
    if (ok) ok=patch(&e,TRUE,NULL);
    if (ok) {
        LONG pending=1; ok=write_exact(e.process,e.allocation+MOVE_STATE,&pending,4);
        LONG state=0; ULONGLONG deadline=GetTickCount64()+2000;
        while (ok && state!=3 && GetTickCount64()<deadline) {
            Sleep(5); ok=read_exact(e.process,e.allocation+MOVE_STATE,&state,4);
        }
        float after[4]; memcpy(after,fixture_car+0x40,16);
        ok=ok && state==3 && fixture_calls==1 && after[0]==11 && after[1]==20 && after[2]==30 && after[3]==-41.25f;
        printf("FIXTURE_MOVEMENT=%s calls=%ld state=%ld\n",ok ? "PASS" : "FAIL",fixture_calls,state);
    }
    BOOL removed=remove_hook(&e);
    Sleep(100);
    InterlockedExchange(&fixture_stop,1);
    BOOL alive=WaitForSingleObject(worker,2000)==WAIT_OBJECT_0; CloseHandle(worker);
    printf("FIXTURE_RESTORE=%s WORKER_SURVIVED=%s\n",removed ? "PASS" : "FAIL",alive ? "PASS" : "FAIL");
    VirtualFree(fixture_function,0,MEM_RELEASE);
    return ok && removed && alive ? 0 : 1;
}

