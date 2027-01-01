#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "build/move_hook.h"
#include "native/air_control.h"

typedef struct {
    void *receiver, *hook;
    uint64_t flags_before, rsp_before;
    unsigned char xmm_before[6][16];
    uint64_t gp_after[7], flags_after, rsp_after, padding;
    unsigned char xmm_after[6][16];
} Fixture;
extern void fixture_invoke(Fixture *ctx);
extern void fixture_return(void);
static volatile LONG calls;
static BYTE *code;
static _Alignas(16) BYTE car[0x600], other[0x600];
static const uint64_t identity = 0x146c4b5f0;

static void WINAPI setter(void *physics, const float *target)
{
    BYTE *receiver = (BYTE *)physics - 0x570;
    memcpy(receiver + 0x40, target, 16);
    memcpy(receiver + 0x50, target, 16);
    InterlockedIncrement(&calls);
}
static void WINAPI linear_setter(void *physics, const float *zero)
{ memcpy((BYTE *)physics-0x550,zero,16); }
static void WINAPI angular_setter(void *physics, const float *zero)
{ memcpy((BYTE *)physics-0x540,zero,16); }
static void WINAPI orientation_setter(void *physics, const float *basis)
{ memcpy((BYTE *)physics-0x4f0,basis,48); }
static void put64(unsigned offset, uint64_t value) { memcpy(code + offset, &value, 8); }
static int check(int pass, const char *name)
{
    printf("%s: %s\n", pass ? "PASS" : "FAIL", name);
    return !pass;
}
static void initialize(Fixture *f, BYTE *receiver)
{
    memset(f, 0, sizeof(*f)); f->receiver = receiver; f->hook = code;
    for (unsigned i = 0; i < sizeof(f->xmm_before); i++) ((BYTE *)f->xmm_before)[i] = (BYTE)(i + 1);
}
static DWORD WINAPI concurrent(void *arg) { fixture_invoke((Fixture *)arg); return 0; }
void entry(void)
{
    int failures = 0;
    code = VirtualAlloc(NULL, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!code) ExitProcess(1);
    memcpy(code, move_hook_bytes, sizeof(move_hook_bytes));
    put64(MOVE_RESUME, (uint64_t)fixture_return); put64(MOVE_SETTER, (uint64_t)setter);
    put64(MOVE_RECEIVER, (uint64_t)car); put64(MOVE_INTERFACE_VTABLE, identity);
    memcpy(car+0x570, &identity, 8); memcpy(other+0x570, &identity, 8);
    float pos[4] = {10, 20, 30, -41.25f}, delta[4] = {1, 0, 0, 0};
    memcpy(car+0x40, pos, 16); memcpy(code+MOVE_DELTA, delta, 16);
    DWORD old;
    if (!VirtualProtect(code, 4096, PAGE_EXECUTE_READ, &old) || !FlushInstructionCache(GetCurrentProcess(), code, 4096)) ExitProcess(1);
    Fixture f; initialize(&f, other); *(LONG *)(code+MOVE_STATE) = 1;
    fixture_invoke(&f);
    failures += check(calls == 0 && *(LONG *)(code+MOVE_STATE) == 1, "reject another vehicle without consuming command");
    initialize(&f, car); *(uint64_t *)(car+0x570) = identity+8; fixture_invoke(&f);
    failures += check(calls == 0, "reject mismatched physics identity");
    memcpy(car+0x570, &identity, 8); fixture_invoke(&f);
    failures += check(calls == 1 && *(LONG *)(code+MOVE_STATE) == 3, "claim and execute one command");
    float after[4]; memcpy(after, car+0x40, 16);
    failures += check(after[0] == 11 && after[1] == 20 && after[2] == 30 && !memcmp((BYTE *)after+12,(BYTE *)pos+12,4), "move X by one metre and preserve Y/Z/fourth component");
    failures += check(!memcmp(code+MOVE_BEFORE,pos,16) && !memcmp(code+MOVE_AFTER,after,16), "record position before and after native setter");
    const uint64_t expected[7] = {0x11,0x22,0x33,0x44,0x55,0x66,0x77};
    failures += check(!memcmp(expected,f.gp_after,sizeof(expected)) && f.rsp_before==f.rsp_after && f.flags_before==f.flags_after, "preserve volatile integer registers, flags and stack");
    BYTE expected_xmm[6][16]; memcpy(expected_xmm,f.xmm_before,sizeof(expected_xmm));
    memset(expected_xmm[1],0,16); memcpy(expected_xmm[1],car+0x24,4);
    failures += check(!memcmp(expected_xmm,f.xmm_after,sizeof(expected_xmm)), "preserve XMM0/2/3/4/5 and replay original XMM1 load");
    fixture_invoke(&f); failures += check(calls==1, "completed command cannot execute twice");
    enum { N=8 }; Fixture contexts[N]; HANDLE threads[N];
    *(LONG *)(code+MOVE_STATE)=1;
    for (int i=0;i<N;i++) { initialize(&contexts[i],car); threads[i]=CreateThread(NULL,0,concurrent,&contexts[i],CREATE_SUSPENDED,NULL); if (!threads[i]) ExitProcess(1); }
    for (int i=0;i<N;i++) ResumeThread(threads[i]);
    if (WaitForMultipleObjects(N,threads,TRUE,10000)!=WAIT_OBJECT_0) ExitProcess(1);
    for (int i=0;i<N;i++) CloseHandle(threads[i]);
    failures += check(calls==2 && *(LONG *)(code+MOVE_STATE)==3 && *(LONG *)(code+MOVE_ACTIVE)==0, "eight concurrent consumers execute the pending command exactly once");
    put64(AIR_LINEAR_SETTER,(uint64_t)linear_setter);
    put64(AIR_ANGULAR_SETTER,(uint64_t)angular_setter);
    put64(AIR_ORIENTATION_SETTER,(uint64_t)orientation_setter);
    put64(AIR_DEADLINE,air_read_tsc()+(UINT64_C(1)<<50));
    float basis[12]={1,0,0,0, 0,1,0,0, 0,0,1,0};
    float hold[4]={20,25,-10,0}; memcpy(code+AIR_BASIS,basis,48); memcpy(code+AIR_COMMAND_BASIS,basis,48); memcpy(code+AIR_TARGET,hold,16);
    *(LONG *)(code+MOVE_STATE)=0; *(LONG *)(code+AIR_MODE)=1; *(LONG *)(code+AIR_ENABLED)=1;
    initialize(&f,car); fixture_invoke(&f);
    memcpy(after,car+0x40,16);
    failures += check(after[0]==20 && after[1]==25 && after[2]==-10 && after[3]==pos[3], "airbreak applies absolute position and preserves fourth component");
    float drift[4]={999,888,777,pos[3]}, motion[4]={1,2,3,0};
    memcpy(car+0x40,drift,16); memcpy(car+0x20,motion,16); memcpy(car+0x30,motion,16);
    fixture_invoke(&f); memcpy(after,car+0x40,16);
    BYTE zero[16]={0};
    failures += check(after[0]==20 && after[1]==25 && after[2]==-10 && !memcmp(car+0x20,zero,16) && !memcmp(car+0x30,zero,16) && !memcmp(car+0x80,basis,48), "airbreak holds against simulated gravity, translation and rotation");
    hold[1]=26; memcpy(code+MOVE_DELTA,hold,16); *(LONG *)(code+MOVE_STATE)=1;
    fixture_invoke(&f); memcpy(after,car+0x40,16);
    failures += check(after[1]==26 && *(LONG *)(code+MOVE_STATE)==3, "airbreak consumes a vertical target through the handshake");
    failures += check(!memcmp(expected,f.gp_after,sizeof(expected)) && f.rsp_before==f.rsp_after && f.flags_before==f.flags_after && !memcmp(expected_xmm,f.xmm_after,sizeof(expected_xmm)), "airbreak native calls preserve registers, flags, stack and original load");
    float turned_basis[12]; memcpy(turned_basis,basis,48);
    float turned_forward[2]={0,1};
    air_rotate(turned_basis,turned_forward,-1,0.05f);
    memcpy(code+AIR_COMMAND_BASIS,turned_basis,48); fixture_invoke(&f);
    failures += check(!memcmp(car+0x80,basis,48), "staged orientation cannot affect the car before command publication");
    hold[0]=21; memcpy(code+MOVE_DELTA,hold,16); *(LONG *)(code+MOVE_STATE)=1;
    fixture_invoke(&f); memcpy(after,car+0x40,16);
    failures += check(after[0]==21 && !memcmp(car+0x80,turned_basis,48) && *(LONG *)(code+MOVE_STATE)==3,
        "native hook consumes position and yaw together through the command handshake");
    LONG prior=calls; *(LONG *)(code+AIR_ENABLED)=0; *(LONG *)(code+MOVE_STATE)=1; fixture_invoke(&f);
    failures += check(calls==prior, "disabled airbreak leaves physics alone");
    *(LONG *)(code+AIR_ENABLED)=1; put64(AIR_DEADLINE,0); fixture_invoke(&f);
    failures += check(calls==prior && !*(LONG *)(code+AIR_ENABLED) && *(LONG *)(code+AIR_EXPIRED)==1 && !*(LONG *)(code+AIR_LOCK), "expired host lease disables airbreak without applying movement");
    fixture_invoke(&f);
    failures += check(calls==prior, "expired absolute target cannot fall through into relative movement");
    const float forward[2]={0,-1}; float target[4]={0,0,0,123};
    air_integrate(target,forward,1,0,0,0.05f,8);
    failures += check(fabsf(target[2]+0.4f)<0.0001f && target[0]==0 && target[1]==0 && target[3]==123, "hold W integrates continuous forward movement");
    float right[4]={0},left[4]={0};
    air_integrate(right,forward,0,1,0,0.05f,8); air_integrate(left,forward,0,-1,0,0.05f,8);
    failures += check(fabsf(right[0]+0.4f)<0.0001f && fabsf(left[0]-0.4f)<0.0001f && right[2]==0 && left[2]==0,
        "D and A use the corrected right and left axes");
    float yaw_basis[12]={1,0,0,0, 0,1,0,0, 0,0,-1,0},yaw_forward[2]={0,-1};
    for (unsigned i=0;i<30;i++) air_rotate(yaw_basis,yaw_forward,-1,0.05f);
    float yaw_target[4]={0}; air_integrate(yaw_target,yaw_forward,1,0,0,0.05f,8);
    failures += check(fabsf(yaw_forward[0]-1)<0.0001f && fabsf(yaw_forward[1])<0.0001f &&
        fabsf(yaw_target[0]-0.4f)<0.0001f && fabsf(yaw_target[2])<0.0001f,
        "Q turns left by 90 degrees in 1.5 seconds and W follows the new heading");
    for (unsigned i=0;i<30;i++) air_rotate(yaw_basis,yaw_forward,1,0.05f);
    failures += check(fabsf(yaw_forward[0])<0.0001f && fabsf(yaw_forward[1]+1)<0.0001f &&
        fabsf(yaw_basis[0]-1)<0.0001f && yaw_basis[5]==1 && yaw_basis[3]==0 && yaw_basis[7]==0 && yaw_basis[11]==0,
        "E reverses yaw while preserving basis lengths, vertical axis and padding");
    float faster[4]={0},slower[4]={0};
    air_integrate(faster,forward,1,0,0,0.05f,air_adjust_speed(8,1));
    air_integrate(slower,forward,1,0,0,0.05f,air_adjust_speed(8,-1));
    failures += check(fabsf(faster[2]+0.8f)<0.0001f && fabsf(slower[2]+0.2f)<0.0001f &&
        air_adjust_speed(128,1)==128 && air_adjust_speed(0.5f,-1)==0.5f,
        "speed keys double or halve travel and stay within 0.5 to 128 metres per second");
    float vertical[4]={0,0,0,123}; air_integrate(vertical,forward,0,0,1,0.05f,8);
    air_integrate(vertical,forward,0,0,-1,0.05f,8);
    failures += check(vertical[1]==0 && vertical[3]==123, "Shift and Ctrl move up and down without changing metadata");
    float diagonal[4]={0}; air_integrate(diagonal,forward,1,1,1,0.05f,8);
    failures += check(fabsf(sqrtf(diagonal[0]*diagonal[0]+diagonal[1]*diagonal[1]+diagonal[2]*diagonal[2])-0.4f)<0.0001f, "diagonal input has the same speed as a single direction");
    VirtualFree(code,0,MEM_RELEASE);
    printf("MOVE_HOOK_FIXTURE=%s\n",failures ? "FAIL" : "PASS"); fflush(NULL); ExitProcess(failures ? 1 : 0);
}
