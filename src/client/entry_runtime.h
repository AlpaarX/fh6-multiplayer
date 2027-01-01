#pragma once
/* Process/session entry orchestration: CLI compatibility, exclusive session
 * ownership, cooperative stop channels, dispatch, and handle release. Requires
 * vehicle_runtime.h and client/session_runtime.h in this translation unit.
 * This header never changes native object ownership or cleanup policy. */
#ifdef FH6_TRAINER_APP
#include "trainer/trainer_entry.h"
#else
void entry(void)
{
    const WCHAR *cmd=GetCommandLineW();BOOL fixture_mode=FALSE;unsigned mode=0;
#ifdef FH6_CLIENT_PRODUCTION
    if(wcsstr(cmd,L"--startup"))ExitProcess(startup_run());
#endif
    for(const WCHAR *p=cmd;*p;p++) {
#ifdef FH6_CLIENT_PRODUCTION
        if(!wcsncmp(p,L"--fixture",9) || !wcsncmp(p,L"--module-fixture",16) ||
           !wcsncmp(p,L"--world-exit-",13)) {
            puts("CLIENT_REFUSED=research-mode-use-spawn_once.exe");ExitProcess(2);
        }
#endif
#ifndef FH6_CLIENT_PRODUCTION
        if(!wcsncmp(p,L"--world-exit-child",18)) { Sleep(300);ExitProcess(0); }
        if(!wcsncmp(p,L"--world-exit-fixture",20))ExitProcess(world_exit_fixture());
#endif
        if(!wcsncmp(p,L"--chat-off",10)) {
            HWND overlay=FindWindowW(L"FH6MPChatOverlay",NULL);
            BOOL sent=overlay && PostMessageW(overlay,WM_CLOSE,0,0);
            puts(sent ? "CHAT_DISABLE_REQUESTED=yes":"CHAT_DISABLE_REQUESTED=no-overlay");
            ExitProcess(sent ? 0:1);
        }
#ifndef FH6_CLIENT_PRODUCTION
        if(!wcsncmp(p,L"--module-fixture",16))ExitProcess(sp_module_fixture());
        if(!wcsncmp(p,L"--fixture",9))fixture_mode=TRUE;
#endif
        if(!wcsncmp(p,L"--observe",9))mode=1;
        if(!wcsncmp(p,L"--observe-long",14))sp_observe_ms=80000;
        if(!wcsncmp(p,L"--trial",7))mode=2;
        if(!wcsncmp(p,L"--spawn",7))mode=3;
        if(!wcsncmp(p,L"--hotkeys",9))mode=4;
        if(!wcsncmp(p,L"--network",9)) { mode=6;sp_module_route=TRUE; }
        if(!wcsncmp(p,L"--application-network",21)) { mode=6;sp_module_route=FALSE; }
        if(!wcsncmp(p,L"--module-observe",16)) { mode=1;sp_module_route=TRUE;sp_observe_ms=60000; }
        if(!wcsncmp(p,L"--trainer",9)) { puts("TRAINER_REFUSED=use-ForzaTrainer.exe");ExitProcess(2); }
        if(!wcsncmp(p,L"--module-network",16)) { mode=6;sp_module_route=TRUE; }
        if(!wcsncmp(p,L"--module-copy-trial",19)) { mode=2;sp_module_route=TRUE;sp_copy_trial_ms=60000; }
        if(!wcsncmp(p,L"--recover-idle",14))mode=5;
        if(!wcsncmp(p,L"--stop-test",11)) {
            HANDLE event=OpenEventW(EVENT_MODIFY_STATE,FALSE,L"Local\\FH6MPTestStop");
            BOOL stopped=event && SetEvent(event);if(event)CloseHandle(event);ExitProcess(stopped ? 0:1);
        }
        if(!wcsncmp(p,L"--windows",9))ExitProcess(sp_windows());
    }
#ifndef FH6_CLIENT_PRODUCTION
    if(fixture_mode)ExitProcess(sp_fixture());
#else
    (void)fixture_mode;
#endif
    HANDLE session_lock=NULL;
    if(mode) {
        session_lock=CreateMutexW(NULL,FALSE,L"Local\\FH6MPSpawnSession");
        DWORD acquired=session_lock ? WaitForSingleObject(session_lock,0):WAIT_FAILED;
        if(acquired!=WAIT_OBJECT_0 && acquired!=WAIT_ABANDONED) {
            puts("SPAWN_REFUSED=another-spawn-helper-is-running");ExitProcess(1);
        }
    }
    SetConsoleCtrlHandler(stop_handler,TRUE);
    if(mode==6) {
        WCHAR test_cycles[16];
        if(GetEnvironmentVariableW(L"FH6MP_TEST_CYCLES",test_cycles,16)) {
            sp_launcher_stop=CreateEventW(NULL,TRUE,FALSE,L"Local\\FH6MPTestStop");
            if(!sp_launcher_stop)ExitProcess(1);
        }
    }
    if(mode==6) {
        WCHAR event_name[128];
        if(GetEnvironmentVariableW(L"FH6MP_STOP_EVENT",event_name,128)) {
            sp_launcher_stop=OpenEventW(SYNCHRONIZE,FALSE,event_name);
            if(!sp_launcher_stop) { puts("NETWORK_REFUSED=launcher-stop-channel");ExitProcess(1); }
        }
    }
    int result=mode==6 ? sp_network():mode==5 ? sp_recover_idle():mode==4 ? sp_hotkeys():sp_live(mode);
    if(sp_launcher_stop)CloseHandle(sp_launcher_stop);
    if(session_lock) { ReleaseMutex(session_lock);CloseHandle(session_lock); }
    ExitProcess(result);
}

#endif
