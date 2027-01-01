#include "native/movement_support.h"
#include "native_move_fixture.h"

static int game_mode(unsigned mode, ULONGLONG session_deadline)
{
    DWORD pid=0; PROCESSENTRY32W item; item.dwSize=sizeof(item);
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if (snap==INVALID_HANDLE_VALUE) return 1;
    if (Process32FirstW(snap,&item)) do {
        if (!lstrcmpiW(item.szExeFile,L"forzahorizon6.exe")) {
            if (pid) { CloseHandle(snap); puts("Multiple game processes; refusing."); return 1; }
            pid=item.th32ProcessID;
        }
    } while (Process32NextW(snap,&item));
    CloseHandle(snap);
    if (!pid) { puts("Game not found."); return 1; }
    MODULEENTRY32W module; module.dwSize=sizeof(module);
    snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);
    if (snap==INVALID_HANDLE_VALUE) return 1;
    BOOL found=FALSE;
    if (Module32FirstW(snap,&module)) do {
        if (!lstrcmpiW(module.szModule,L"forzahorizon6.exe")) { found=TRUE; break; }
    } while (Module32NextW(snap,&module));
    CloseHandle(snap);
    BYTE digest[32];
    if (!found || !hash_file(module.szExePath,digest) || memcmp(digest,expected_digest,32)) { puts("Unsupported executable fingerprint."); return 1; }
    DWORD rights=PROCESS_QUERY_INFORMATION|PROCESS_VM_READ;
    if (mode) rights|=PROCESS_VM_WRITE|PROCESS_VM_OPERATION;
    HANDLE p=OpenProcess(rights,FALSE,pid);
    if (!p) return 1;
    ULONG_PTR base=(ULONG_PTR)module.modBaseAddr; Player player;
    BOOL debugged=FALSE;
    BOOL ok=known_header(p,base) && CheckRemoteDebuggerPresent(p,&debugged) && !debugged &&
        equal_memory(p,base+0x31cf327,original_instruction,5) && find_player(p,base,&player);
    float v2=0;
    if (ok) {
        v2=player.velocity[0]*player.velocity[0]+player.velocity[1]*player.velocity[1]+player.velocity[2]*player.velocity[2];
        printf("PREFLIGHT_IDENTITY=PASS windows_pid=%lu owner=0x%llx receiver=0x%llx\n",pid,(ULONGLONG)player.owner,(ULONGLONG)(player.physics-0x570));
        printf("XYZ=(%.6f, %.6f, %.6f) velocity=(%.3f, %.3f, %.3f)\n",player.position[0],player.position[1],player.position[2],player.velocity[0],player.velocity[1],player.velocity[2]);
        printf("PARKED=%s (requires speed below 0.5 m/s)\n",v2<0.25f ? "YES" : "NO");
    } else puts("PREFLIGHT_IDENTITY=FAIL; no writes performed.");
    if (!mode || !ok) {
        CloseHandle(p); puts("READ_ONLY: no game writes performed."); return ok ? 0 : 1;
    }
    if (v2>=0.25f && mode!=4) { CloseHandle(p); puts("REFUSED: park before testing."); return 1; }
    if (mode==4) {
        puts("WAITING_FOR_F8: foreground Solo, park, press F8 for +3 m forward; F9 stops. No hook installed while waiting."); fflush(NULL);
        BOOL was_down=(GetAsyncKeyState(VK_F8)&0x8000)!=0, fired=FALSE;
        ULONGLONG deadline=session_deadline;
        while (GetTickCount64()<deadline) {
            Sleep(20);
            DWORD foreground_pid=0;
            GetWindowThreadProcessId(GetForegroundWindow(),&foreground_pid);
            if (foreground_pid==pid && (GetAsyncKeyState(VK_F9)&0x8000)) {
                user_stop=TRUE; CloseHandle(p); puts("STOPPED_BY_F9: no hook installed."); return 0;
            }
            BOOL down=(GetAsyncKeyState(VK_F8)&0x8000)!=0;
            if (down && !was_down && foreground_pid==pid) {
                Player candidate;
                if (!find_player(p,base,&candidate)) {
                    puts("F8_IGNORED: current player unavailable; still listening."); fflush(NULL);
                } else {
                    float speed=sqrtf(candidate.velocity[0]*candidate.velocity[0]+candidate.velocity[1]*candidate.velocity[1]+candidate.velocity[2]*candidate.velocity[2]);
                    if (speed>=0.5f) {
                        printf("F8_IGNORED: speed=%.3f m/s; brake to a complete stop, then press F8 again. Still listening.\n",speed); fflush(NULL);
                    } else { fired=TRUE; break; }
                }
            }
            was_down=down;
        }
        if (!fired) { CloseHandle(p); puts("F8_WAIT_EXPIRED: no hook installed."); return 1; }
        if (!find_player(p,base,&player)) { CloseHandle(p); puts("REFUSED: current player unavailable after F8."); return 1; }
        v2=player.velocity[0]*player.velocity[0]+player.velocity[1]*player.velocity[1]+player.velocity[2]*player.velocity[2];
        if (v2>=0.25f) { CloseHandle(p); puts("REFUSED: car is moving after F8."); return 1; }
        mode=3;
    }
    /* Recheck the native setter's first complete instructions for this build. */
    static const BYTE setter_prefix[]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x0f,0x10,0x0a};
    if (!equal_memory(p,base+0x31d7280,setter_prefix,sizeof(setter_prefix))) {
        CloseHandle(p); puts("REFUSED: setter fingerprint mismatch."); return 1;
    }
    Experiment e={.process=p,.pid=pid,.site=base+0x31cf327,
        .receiver=player.physics-0x570,.interface_vtable=base+0x6c4b5f0,.setter=base+0x31d7280,.delta={1,0,0,0}};
    if (mode==3) {
        float forward[3];
        if (!read_xyz(p,e.receiver+0xa0,forward)) { CloseHandle(p); return 1; }
        float length=sqrtf(forward[0]*forward[0]+forward[2]*forward[2]);
        if (!isfinite(length) || length<0.5f || length>1.1f) { CloseHandle(p); puts("REFUSED: invalid forward basis."); return 1; }
        e.delta[0]=3.0f*forward[0]/length; e.delta[2]=3.0f*forward[2]/length;
    }
    printf("PLANNED_DELTA=(%.6f,%.6f,%.6f)\n",e.delta[0],e.delta[1],e.delta[2]); fflush(NULL);
    ok=allocate_hook(&e);
    if (ok) ok=patch(&e,TRUE,&player);
    ULONGLONG hits=0; LONG state=0;
    if (ok) {
        ULONGLONG deadline=GetTickCount64()+2000;
        while (ok && !hits && GetTickCount64()<deadline) {
            Sleep(10);
            ok=read_exact(p,e.allocation+MOVE_HITS,&hits,8) && same_player(p,&player);
        }
        printf("HOOK_OBSERVATION hits=%llu\n",hits); fflush(NULL);
        if (!hits) ok=FALSE;
    }
    if (ok && mode>=2) {
        Player armed;
        ok=find_player(p,base,&armed) && armed.owner==player.owner && armed.physics==player.physics;
        if (ok) {
            float speed2=armed.velocity[0]*armed.velocity[0]+armed.velocity[1]*armed.velocity[1]+armed.velocity[2]*armed.velocity[2];
            ok=speed2<0.25f;
        }
        LONG pending=1;
        if (ok) ok=write_exact(p,e.allocation+MOVE_STATE,&pending,4);
        /* Background free roam can update at roughly one frame per second. */
        ULONGLONG deadline=GetTickCount64()+5000;
        while (ok && state!=3 && GetTickCount64()<deadline) {
            Sleep(2);
            if (GetAsyncKeyState(VK_F9)&0x8000) { user_stop=TRUE; ok=FALSE; break; }
            ok=read_exact(p,e.allocation+MOVE_STATE,&state,4) && same_player(p,&player);
        }
        float before[4]={0},after[4]={0};
        ok=ok && state==3 && read_exact(p,e.allocation+MOVE_BEFORE,before,16) && read_exact(p,e.allocation+MOVE_AFTER,after,16);
        printf("MOVEMENT=%s state=%ld before=(%.6f,%.6f,%.6f) after=(%.6f,%.6f,%.6f)\n",
            ok ? "APPLIED" : "UNCONFIRMED",state,before[0],before[1],before[2],after[0],after[1],after[2]);
        if (ok) ok=fabsf((after[0]-before[0])-e.delta[0])<0.01f && after[1]==before[1] &&
            fabsf((after[2]-before[2])-e.delta[2])<0.01f && !memcmp(before+3,after+3,4);
    }
    BOOL restored=remove_hook(&e);
    printf("ORIGINAL_CODE_RESTORED=%s remote_allocation_released=%s\n",restored ? "YES" : "NO",e.allocation ? "NO" : "YES");
    fflush(NULL); CloseHandle(p);
    ok=ok && restored;
    return ok ? 0 : 1;
}
void entry(void)
{
    const WCHAR *command=GetCommandLineW();
    BOOL test=FALSE, repeat=FALSE; unsigned mode=0;
    for (const WCHAR *p=command;*p;p++) {
        if (!wcsncmp(p,L"--fixture",9)) test=TRUE;
        if (!wcsncmp(p,L"--observe",9)) mode=1;
        if (!wcsncmp(p,L"--move-x-one",12)) mode=2;
        if (!wcsncmp(p,L"--move-forward",14)) mode=3;
        if (!wcsncmp(p,L"--wait-f8-forward",17)) mode=4;
        if (!wcsncmp(p,L"--repeat-f8-forward",19)) { mode=4; repeat=TRUE; }
    }
    ULONGLONG deadline=GetTickCount64()+300000;
    unsigned completed=0;
    int status;
    if (test) status=fixture();
    else {
        if (repeat) { puts("REPEAT_SESSION: up to 20 forward steps in 300 seconds. F8 moves once per press; F9 stops. Release F8 between steps."); fflush(NULL); }
        do {
            status=game_mode(mode,deadline);
            if (status || user_stop) break;
            ++completed;
            if (repeat) { printf("STEP_COMPLETE=%u READY_FOR_NEXT_F8\n",completed); fflush(NULL); }
        } while (repeat && completed<20 && GetTickCount64()<deadline);
        if (repeat) printf("REPEAT_SESSION_ENDED completed=%u stopped_by_f9=%s\n",completed,user_stop ? "yes" : "no");
    }
    fflush(NULL); ExitProcess(status);
}
