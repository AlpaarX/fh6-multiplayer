#include "native/airbreak_support.h"
#include "native_airbreak_fixture.h"

static int watch_game_exit(void)
{
    DWORD pid=0; PROCESSENTRY32W item; item.dwSize=sizeof(item);
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if (snap==INVALID_HANDLE_VALUE) return 1;
    if (Process32FirstW(snap,&item)) do {
        if (!lstrcmpiW(item.szExeFile,L"forzahorizon6.exe")) {
            if (pid) { CloseHandle(snap); puts("WATCH_REFUSED: multiple game processes."); return 1; }
            pid=item.th32ProcessID;
        }
    } while (Process32NextW(snap,&item));
    CloseHandle(snap);
    if (!pid) { puts("WATCH_GAME_NOT_FOUND"); return 1; }
    HANDLE p=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!p) return 1;
    printf("WATCH_READY windows_pid=%lu read_only=yes duration_seconds=180\n",pid); fflush(NULL);
    ULONGLONG start=GetTickCount64(); DWORD wait=WAIT_TIMEOUT;
    while ((wait=WaitForSingleObject(p,1000))==WAIT_TIMEOUT && GetTickCount64()-start<180000) {
        if (key(VK_F9)) { puts("WATCH_STOPPED_BY_F9"); break; }
    }
    DWORD code=STILL_ACTIVE; BOOL got=GetExitCodeProcess(p,&code);
    if (got && code!=STILL_ACTIVE) printf("WATCH_GAME_EXIT code=0x%08lx elapsed_ms=%llu\n",code,GetTickCount64()-start);
    else printf("WATCH_END alive=%s elapsed_ms=%llu\n",got && code==STILL_ACTIVE ? "yes" : "unknown",GetTickCount64()-start);
    CloseHandle(p); fflush(NULL); return got && wait!=WAIT_FAILED ? 0 : 1;
}
static int exit_capture_fixture(void)
{
    WCHAR path[MAX_PATH],command[MAX_PATH+64];
    DWORD length=GetModuleFileNameW(NULL,path,MAX_PATH);
    if (!length || length>=MAX_PATH) return 1;
    lstrcpyW(command,L"\""); lstrcatW(command,path); lstrcatW(command,L"\" --exit-probe-child");
    STARTUPINFOW startup; PROCESS_INFORMATION process;
    memset(&startup,0,sizeof(startup)); startup.cb=sizeof(startup); memset(&process,0,sizeof(process));
    if (!CreateProcessW(path,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&startup,&process)) return 1;
    CloseHandle(process.hThread);
    DWORD wait=WaitForSingleObject(process.hProcess,5000),code=STILL_ACTIVE;
    BOOL ok=wait==WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess,&code) && code==0xe0424648;
    Experiment ended={.process=process.hProcess,.pid=process.dwProcessId,.allocation=0xdead0000,.installed=TRUE};
    ok=ok && note_target_exit(&ended) && !ended.allocation && !ended.installed;
    printf("EXIT_CAPTURE_FIXTURE=%s code=0x%08lx no_dead_process_restoration_attempted=yes\n",ok ? "PASS" : "FAIL",code);
    CloseHandle(process.hProcess); fflush(NULL); return ok ? 0 : 1;
}
static int delayed_exit_fixture(void)
{
    WCHAR path[MAX_PATH],command[MAX_PATH+64];
    DWORD length=GetModuleFileNameW(NULL,path,MAX_PATH);
    if (!length || length>=MAX_PATH) return 1;
    lstrcpyW(command,L"\""); lstrcatW(command,path); lstrcatW(command,L"\" --delayed-exit-child");
    STARTUPINFOW startup; PROCESS_INFORMATION process;
    memset(&startup,0,sizeof(startup)); startup.cb=sizeof(startup);
    memset(&process,0,sizeof(process));
    if (!CreateProcessW(path,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&startup,&process)) return 1;
    CloseHandle(process.hThread);
    Experiment e={.process=process.hProcess,.pid=process.dwProcessId};
    DWORD initial=0,final=STILL_ACTIVE;
    BOOL alive=GetExitCodeProcess(e.process,&initial) && initial==STILL_ACTIVE;
    BOOL observed=observe_after_cleanup(&e,5000);
    BOOL got=GetExitCodeProcess(e.process,&final);
    BOOL ok=alive && !observed && target_exited && got && final==0;
    printf("DELAYED_EXIT_FIXTURE=%s initially_alive=%s delayed_exit_detected=%s windows_exit_code=0x%08lx\n",
        ok ? "PASS" : "FAIL",alive ? "yes" : "no",target_exited ? "yes" : "no",final);
    CloseHandle(e.process); fflush(NULL); return ok ? 0 : 1;
}
static int idle_hook_test(BOOL guarded, ULONGLONG duration, BOOL periodic)
{
    Experiment e; Player player;
    if (!connect_game(&e,&player)) { puts("IDLE_HOOK_PREFLIGHT_FAILED: no hook installed."); return 1; }
    e.receiver=player.physics-0x570;
    const LONG one=1;
    /* Cleanup must own the same guard as setup, including failure paths. */
    IntegrityGuard *guard=&active_guard;
    memset(guard,0,sizeof(*guard));
    BOOL ok=!guarded || prepare_integrity_guard(&e,player.base,guard);
    if (!ok) puts("GUARDED_IDLE_REFUSED: integrity reference bytes/pointer do not match this build.");
    if (ok) ok=allocate_hook(&e) && put_control(&e,AIR_MODE,&one,4);
    if (ok && guarded) { ok=exchange_integrity_guard(&e,guard,TRUE); if (ok) Sleep(300); }
    if (ok) ok=patch(&e,TRUE,&player);
    ULONGLONG start=GetTickCount64(),report_at=start,hits=0,next_window=start+10000; unsigned windows=0;
    BOOL aborted=FALSE;
    printf("IDLE_HOOK_START installed=%s duration_seconds=%llu native_setter_calls=0 movement=disabled\n",ok ? "yes" : "no",duration/1000); fflush(NULL);
    while (ok && GetTickCount64()-start<duration) {
        Sleep(20);
        if (note_target_exit(&e)) { ok=FALSE; break; }
        if (key(VK_F9)) { puts("IDLE_HOOK_ABORT=F9"); aborted=TRUE; break; }
        if (!same_player(e.process,&player) || !read_exact(e.process,e.allocation+MOVE_HITS,&hits,8)) { ok=FALSE; break; }
        if (periodic && GetTickCount64()>=next_window) {
            ok=refresh_integrity_window(&e,guard);
            ++windows; next_window+=10000;
            if (GetTickCount64()>=next_window) { puts("IDLE_WINDOW_DEADLINE_MISSED"); ok=FALSE; }
            if (!ok) break;
        }
        if (GetTickCount64()-report_at>=1000) {
            printf("IDLE_HOOK_TICK elapsed_ms=%llu hits=%llu\n",GetTickCount64()-start,hits); fflush(NULL); report_at=GetTickCount64();
        }
    }
    BOOL completed=ok && !aborted && GetTickCount64()-start>=duration;
    /* Original instructions must be back before the checker callback returns. */
    BOOL restored=TRUE;
    if (guard->installed && !note_target_exit(&e)) {
        restored=restore_guarded_code(&e,guard);
    }
    if (target_exited) guard->installed=FALSE;
    if (!end_airbreak(&e,"idle-diagnostic-end")) restored=FALSE;
    /* A live handle at restoration is insufficient: the previous game exited
     * about three seconds later. Retain it and observe the aftermath. */
    ULONGLONG post_start=GetTickCount64();
    BOOL post_observed=FALSE;
    if (restored && !target_exited) {
        puts("IDLE_POSTCHECK_START duration_seconds=30 no_hook_installed=yes callback_original=yes"); fflush(NULL);
        post_observed=observe_after_cleanup(&e,30000);
    }
    DWORD code=STILL_ACTIVE; GetExitCodeProcess(e.process,&code);
    BOOL passed=completed && restored && post_observed && !target_exited;
    printf("IDLE_HOOK_RESULT survived=%s guarded=%s periodic=%s clean_windows=%u total_elapsed_ms=%llu post_cleanup_ms=%llu hits=%llu windows_exit_code=0x%08lx cleanup=%s callback_restored=%s\n",
        !target_exited && code==STILL_ACTIVE ? "yes" : "no",guarded ? "yes" : "no",periodic ? "yes" : "no",windows,GetTickCount64()-start,GetTickCount64()-post_start,hits,code,restored ? "complete" : "FAILED",guard->installed ? "NO" : "yes"); fflush(NULL);
    printf("IDLE_HOOK_VERDICT=%s full_duration=%s aborted=%s post_cleanup_observed=%s\n",
        passed ? "PASS" : "FAIL",completed ? "yes" : "no",aborted ? "yes" : "no",post_observed ? "yes" : "no"); fflush(NULL);
    CloseHandle(e.process); return passed ? 0 : 1;
}
static int guard_fixture(void)
{
    BYTE *function=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    ULONG_PTR *slot=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if (!function || !slot) return 1;
    memcpy(function,original_instruction,5); *slot=0x11111111;
    DWORD old; if (!VirtualProtect(slot,4096,PAGE_READONLY,&old)) return 1;
    Experiment e={.process=GetCurrentProcess(),.pid=GetCurrentProcessId(),.site=(ULONG_PTR)function};
    IntegrityGuard g={.address=(ULONG_PTR)slot,.original=0x11111111,.replacement=0x22222222};
    BOOL ok=allocate_hook(&e) && exchange_integrity_guard(&e,&g,TRUE) && *slot==g.replacement && g.installed;
    MEMORY_BASIC_INFORMATION memory; VirtualQuery(slot,&memory,sizeof(memory));
    ok=ok && memory.Protect==PAGE_READONLY;
    if (g.installed) ok=exchange_integrity_guard(&e,&g,FALSE) && ok;
    VirtualQuery(slot,&memory,sizeof(memory));
    ok=ok && *slot==g.original && !g.installed && memory.Protect==PAGE_READONLY;
    BOOL removed=remove_hook(&e); VirtualFree(function,0,MEM_RELEASE); VirtualFree(slot,0,MEM_RELEASE);
    printf("INTEGRITY_GUARD_FIXTURE=%s callback_and_page_protection_restored=yes\n",ok && removed ? "PASS" : "FAIL"); fflush(NULL);
    return ok && removed ? 0 : 1;
}
static int active_window_test(void)
{
    Experiment e; Player player;
    uint64_t frequency=calibrate_tsc();
    if (!frequency || !connect_game(&e,&player)) { puts("ACTIVE_PREFLIGHT_FAILED no_hook_installed=yes"); return 1; }
    float target[4],forward[2],origin[4];
    _Alignas(16) float basis[12];
    BOOL ok=begin_airbreak(&e,&player,target,forward,basis,frequency);
    if (!ok) { CloseHandle(e.process); return 1; }
    memcpy(origin,target,sizeof(origin));
    ULONGLONG start=GetTickCount64(),next_window=start+10000,report_at=start;
    const ULONGLONG duration=180000;
    unsigned windows=0; BOOL aborted=FALSE; ULONGLONG frames=0;
    puts("ACTIVE_TEST_START duration_seconds=180 post_cleanup_seconds=60 periodic_seconds=10 movement=bounded-out-and-back max_forward_metres=2 max_rise_metres=1 F9=abort"); fflush(NULL);
    while (ok && GetTickCount64()-start<duration) {
        Sleep(10);
        if (note_target_exit(&e)) { ok=FALSE; break; }
        if (key(VK_F9)) { aborted=TRUE; break; }
        if (!same_player(e.process,&player)) { puts("ACTIVE_TEST_CAR_CHANGED"); ok=FALSE; break; }
        ULONGLONG now=GetTickCount64();
        if (now>=next_window) {
            ok=refresh_integrity_window(&e,&active_guard) && resume_air_after_window(&e,frequency);
            ++windows; next_window+=10000;
            if (!ok || GetTickCount64()>=next_window) { ok=FALSE; break; }
            now=GetTickCount64();
        }
        float elapsed=(float)(now-start)/1000.0f,amount=0;
        if (elapsed>=20 && elapsed<40) amount=(elapsed-20)/20;
        else if (elapsed>=40 && elapsed<60) amount=(60-elapsed)/20;
        target[0]=origin[0]+forward[0]*2*amount;
        target[1]=origin[1]+amount;
        target[2]=origin[2]+forward[1]*2*amount;
        LONG state=0,enabled=0;
        uint64_t lease=air_read_tsc()+frequency*2;
        ok=read_exact(e.process,e.allocation+AIR_ENABLED,&enabled,4) && enabled &&
            read_exact(e.process,e.allocation+MOVE_STATE,&state,4) && put_control(&e,AIR_DEADLINE,&lease,8);
        if (ok && (state==0 || state==3)) {
            const LONG pending=1;
            ok=put_control(&e,MOVE_DELTA,target,16) && put_control(&e,MOVE_STATE,&pending,4);
        }
        if (ok && now-report_at>=5000) {
            float actual[3];
            ok=read_xyz(e.process,e.receiver+0x40,actual) && read_exact(e.process,e.allocation+AIR_FRAMES,&frames,8);
            if (ok) printf("ACTIVE_TEST_TICK elapsed_ms=%llu frames=%llu actual=(%.3f,%.3f,%.3f) target=(%.3f,%.3f,%.3f)\n",
                now-start,frames,actual[0],actual[1],actual[2],target[0],target[1],target[2]);
            fflush(NULL); report_at=now;
        }
    }
    BOOL completed=ok && !aborted && GetTickCount64()-start>=duration && frames>100;
    BOOL restored=end_airbreak(&e,"active-stability-test-end");
    BOOL post=restored && !target_exited && observe_after_cleanup(&e,60000);
    BOOL passed=completed && restored && post && !target_exited;
    printf("ACTIVE_TEST_RESULT=%s completed=%s aborted=%s frames=%llu clean_windows=%u cleanup=%s post_cleanup_60s=%s\n",
        passed ? "PASS" : "FAIL",completed ? "yes" : "no",aborted ? "yes" : "no",frames,windows,
        restored ? "verified" : "FAILED",post ? "survived" : "FAILED"); fflush(NULL);
    CloseHandle(e.process); return passed ? 0 : 1;
}
void entry(void)
{
    const WCHAR *command=GetCommandLineW();BOOL auto_enable=FALSE;
    for (const WCHAR *p=command;*p;p++) {
        if (!wcsncmp(p,L"--enable",8))auto_enable=TRUE;
        if (!wcsncmp(p,L"--delayed-exit-child",20)) { Sleep(2000); ExitProcess(0); }
        if (!wcsncmp(p,L"--delayed-exit-probe",20)) ExitProcess(delayed_exit_fixture());
        if (!wcsncmp(p,L"--exit-probe-child",18)) { Sleep(50); ExitProcess(0xe0424648); }
        if (!wcsncmp(p,L"--exit-probe",12)) ExitProcess(exit_capture_fixture());
        if (!wcsncmp(p,L"--fixture",9)) ExitProcess(air_fixture());
        if (!wcsncmp(p,L"--watch-game",12)) ExitProcess(watch_game_exit());
        if (!wcsncmp(p,L"--idle-hook-test",16)) ExitProcess(idle_hook_test(FALSE,15000,FALSE));
        if (!wcsncmp(p,L"--guarded-idle-test",19)) ExitProcess(idle_hook_test(TRUE,15000,FALSE));
        if (!wcsncmp(p,L"--guarded-idle-long",19)) ExitProcess(idle_hook_test(TRUE,60000,FALSE));
        if (!wcsncmp(p,L"--window-idle-test",18)) ExitProcess(idle_hook_test(TRUE,60000,TRUE));
        if (!wcsncmp(p,L"--active-window-test",20)) ExitProcess(active_window_test());
        if (!wcsncmp(p,L"--guard-fixture",15)) ExitProcess(guard_fixture());
    }
    HANDLE mutex=CreateMutexW(NULL,FALSE,L"Local\\FH6AirbreakController");
    if (!mutex || GetLastError()==ERROR_ALREADY_EXISTS) { puts("Another airbreak controller is already running."); fflush(NULL); ExitProcess(1); }
    HANDLE session=CreateMutexW(NULL,FALSE,L"Local\\FH6MPSpawnSession");
    DWORD acquired=session ? WaitForSingleObject(session,0):WAIT_FAILED;
    if(acquired!=WAIT_OBJECT_0 && acquired!=WAIT_ABANDONED) {
        puts("AIRBREAK_REFUSED: disconnect multiplayer and wait for cleanup first.");fflush(NULL);
        if(session)CloseHandle(session);CloseHandle(mutex);ExitProcess(1);
    }
    SetConsoleCtrlHandler(stop_handler,TRUE);
    Experiment e; Player player;
    uint64_t frequency=calibrate_tsc();
    if (!frequency || !connect_game(&e,&player)) { puts("AIRBREAK_PREFLIGHT_FAILED: no game hook installed."); fflush(NULL); CloseHandle(mutex); ExitProcess(1); }
    printf("AIRBREAK_READY: periodic original-code/callback windows, 1 second every 10 seconds. F8 toggles. W/S forward/back, A/D strafe, Q/E turn left/right, Shift up, Ctrl down. - halves speed; = doubles speed (0.5–128 m/s), initially 8 m/s. F9 exits. No idle timeout; active mode turns OFF after 10 minutes.\n"); fflush(NULL);
    if(auto_enable) { puts("AIRBREAK_ARMED: enables once when the parked game is focused; F9 cancels.");fflush(NULL); }
    float target[4]={0}, forward[2]={0};
    _Alignas(16) float basis[12]={0};
    float movement_speed=8;
    ULONGLONG auto_attempt_at=0;
    BOOL active=FALSE, was_f8=key(VK_F8), ok=TRUE;
    BOOL was_slower=key(VK_OEM_MINUS)||key(VK_SUBTRACT),was_faster=key(VK_OEM_PLUS)||key(VK_ADD);
    ULONGLONG active_deadline=0, next_window=0, cleanup_at=0, last=GetTickCount64(), identity_at=0, report_at=0, liveness_at=0;
    while (!InterlockedCompareExchange(&stop_requested,0,0)) {
        Sleep(8);
        ULONGLONG now=GetTickCount64(); float dt=(float)(now-last)/1000.0f; last=now;
        BOOL focused=foreground(e.pid), down=key(VK_F8);
        BOOL slower=key(VK_OEM_MINUS)||key(VK_SUBTRACT),faster=key(VK_OEM_PLUS)||key(VK_ADD);
        int speed_change=(int)(faster&&!was_faster)-(int)(slower&&!was_slower);
        was_slower=slower; was_faster=faster;
        if (focused && speed_change) {
            movement_speed=air_adjust_speed(movement_speed,speed_change);
            printf("AIRBREAK_SPEED metres_per_second=%.3f\n",movement_speed); fflush(NULL);
        }
        if (now-liveness_at>=1000) {
            DWORD exit_code=0;
            if (!GetExitCodeProcess(e.process,&exit_code) || exit_code!=STILL_ACTIVE) { note_target_exit(&e); puts("AIRBREAK_STOP_REQUESTED=game-exited"); break; }
            liveness_at=now;
        }
        if (key(VK_F9)) { puts("AIRBREAK_STOP_REQUESTED=F9"); break; }
        if (active && now>=active_deadline) {
            if (!end_airbreak(&e,"active-time-limit")) { ok=FALSE; break; }
            cleanup_at=GetTickCount64();
            active=FALSE; puts("AIRBREAK_WAITING: active time limit reached; F8 can enable again."); fflush(NULL);
        }
        if (active && !focused) {
            if (!end_airbreak(&e,"focus-lost")) { ok=FALSE; break; }
            cleanup_at=GetTickCount64();
            active=FALSE;
        }
        if (down && !was_f8) {
            printf("AIRBREAK_KEY=F8 game_focused=%s\n",focused ? "yes" : "no"); fflush(NULL);
        }
        BOOL auto_attempt=auto_enable && focused && now-auto_attempt_at>=1000;
        if(auto_attempt)auto_attempt_at=now;
        if ((focused && down && !was_f8) || auto_attempt) {
            if (active) { ok=end_airbreak(&e,"F8"); cleanup_at=GetTickCount64(); active=FALSE; if (!ok) break; }
            else {
                active=begin_airbreak(&e,&player,target,forward,basis,frequency); identity_at=now; report_at=now; last=GetTickCount64();
                if (active) { auto_enable=FALSE;active_deadline=last+600000; next_window=last+10000; }
                if (!active && e.allocation) { ok=FALSE; break; }
            }
        }
        was_f8=down;
        if (!active) continue;
        if (now>=next_window) {
            if (!refresh_integrity_window(&e,&active_guard) || !resume_air_after_window(&e,frequency)) { ok=FALSE; break; }
            next_window+=10000;
            now=GetTickCount64(); last=now; dt=0;
            if (now>=next_window) { puts("AIRBREAK_WINDOW_DEADLINE_MISSED"); ok=FALSE; break; }
        }
        if (now-identity_at>=100) {
            if (!same_player(e.process,&player)) { puts("AIRBREAK_STOP_REQUESTED=car-changed"); break; }
            identity_at=now;
        }
        LONG enabled=0, state=0;
        if (!read_exact(e.process,e.allocation+AIR_ENABLED,&enabled,4) || !enabled ||
            !read_exact(e.process,e.allocation+MOVE_STATE,&state,4)) { puts("AIRBREAK_STOP_REQUESTED=lease-or-read-failure"); ok=FALSE; break; }
        uint64_t lease=air_read_tsc()+frequency*2;
        if (!put_control(&e,AIR_DEADLINE,&lease,8)) { ok=FALSE; break; }
        int front=(int)key('W')-(int)key('S'), side=(int)key('D')-(int)key('A');
        int vertical=(int)key(VK_SHIFT)-(int)key(VK_CONTROL);
        air_rotate(basis,forward,(int)key('E')-(int)key('Q'),dt);
        air_integrate(target,forward,front,side,vertical,dt,movement_speed);
        if (state==0 || state==3) {
            const LONG pending=1;
            if (!put_control(&e,MOVE_DELTA,target,16) || !put_control(&e,AIR_COMMAND_BASIS,basis,48) || !put_control(&e,MOVE_STATE,&pending,4)) { ok=FALSE; break; }
        }
        if (now-report_at>=1000) {
            float actual[3]; ULONGLONG frames=0;
            if (read_xyz(e.process,e.receiver+0x40,actual) && read_exact(e.process,e.allocation+AIR_FRAMES,&frames,8)) {
                printf("AIRBREAK_TICK target=(%.3f,%.3f,%.3f) actual=(%.3f,%.3f,%.3f) frames=%llu\n",target[0],target[1],target[2],actual[0],actual[1],actual[2],frames); fflush(NULL);
            }
            report_at=now;
        }
    }
    if (e.allocation) {
        if (!end_airbreak(&e,"session-end")) ok=FALSE;
        else cleanup_at=GetTickCount64();
    }
    ULONGLONG since_cleanup=cleanup_at ? GetTickCount64()-cleanup_at : 60000;
    if (cleanup_at && ok && !target_exited && since_cleanup<60000) {
        DWORD remaining=(DWORD)(60000-since_cleanup);
        printf("AIRBREAK_POSTCHECK remaining_ms=%lu original_code_and_callback_restored=yes\n",remaining); fflush(NULL);
        if (!observe_after_cleanup(&e,remaining)) ok=FALSE;
    }
    CloseHandle(e.process);ReleaseMutex(session);CloseHandle(session);CloseHandle(mutex);
    printf("AIRBREAK_EXIT cleanup=%s\n",target_exited ? "target-exited" : ok ? "verified" : "check-log"); fflush(NULL); ExitProcess(ok && !target_exited ? 0 : 1);
}
