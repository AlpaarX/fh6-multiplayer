#pragma once
#include <shellapi.h>
#include "trainer/independent_runtime.h"
/* Separate application's entry point. No multiplayer command modes or settings. */
static void trainer_application_log(void)
{
    HANDLE output=GetStdHandle(STD_OUTPUT_HANDLE);
    if(output && output!=INVALID_HANDLE_VALUE && GetFileType(output)!=FILE_TYPE_UNKNOWN)return;
    WCHAR path[1200];DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,1000);
    if(!n || n>=1000)return;
    lstrcatW(path,L"\\ForzaTrainer");
    if(!CreateDirectoryW(path,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS)return;
    lstrcatW(path,L"\\trainer.log");_wfreopen(path,L"a",stdout);_wfreopen(path,L"a",stderr);
}
void entry(void)
{
    int argc=0;WCHAR **argv=CommandLineToArgvW(GetCommandLineW(),&argc);if(!argv)ExitProcess(1);
    unsigned mode=7,amount=0;BOOL probe=FALSE,check=FALSE,stop=FALSE,self_test=FALSE;
    for(int i=1;i<argc;i++) {
        if(!wcscmp(argv[i],L"--trainer"))continue;
        if(!wcscmp(argv[i],L"--self-test"))self_test=TRUE;
        else if(!wcscmp(argv[i],L"--stop") || !wcscmp(argv[i],L"--trainer-stop"))stop=TRUE;
        else if(!wcscmp(argv[i],L"--trainer-money-probe")) { mode=8;probe=TRUE; }
        else if(!wcscmp(argv[i],L"--trainer-world-check")) { mode=9;check=TRUE; }
        else if(!wcscmp(argv[i],L"--trainer-air-check")) { mode=12;check=TRUE; }
        else if(!wcscmp(argv[i],L"--trainer-money-set")) {
            char value[16]={0};DWORD n=GetEnvironmentVariableA("FH6TRAINER_MONEY_AMOUNT",value,sizeof(value));
            BOOL valid=n>0 && n<=9;for(unsigned j=0;j<n && j<sizeof(value);j++)if(value[j]<'0' || value[j]>'9')valid=FALSE;
            if(!valid) { puts("TRAINER_REFUSED=invalid-money-amount");ExitProcess(2); }
            amount=(unsigned)strtoul(value,NULL,10);mode=10;
        }else { puts("TRAINER_REFUSED=unsupported-option standalone_only=yes");ExitProcess(2); }
    }
    BOOL interactive=argc==1;LocalFree(argv);
    if(self_test) {
        BOOL ok=!trainer_ui.enabled && !trainer_input(VK_F6,TRUE) && !trainer_ui.open;
        trainer_ui.enabled=TRUE;ok=ok && trainer_input(VK_F6,TRUE) && trainer_ui.open;
        trainer_input(VK_F6,TRUE);ok=ok && trainer_ui.open;
        trainer_input(VK_F6,FALSE);trainer_input(VK_F6,TRUE);ok=ok && !trainer_ui.open;
        HWND before=GetForegroundWindow();BOOL overlay=trainer_overlay_start(GetCurrentProcessId());
        ok=ok && overlay && SendMessageW(trainer_overlay.window,WM_APP+1,0,0) &&
            (GetWindowLongPtrW(trainer_overlay.window,GWL_EXSTYLE)&WS_EX_NOACTIVATE) && GetForegroundWindow()==before;
        if(overlay) {
            unsigned white=0;
            for(unsigned y=512;y<942;y++)for(unsigned x=0;x<740;x++) {
                unsigned char *p=trainer_overlay.pixels+(y*1024+x)*4;
                if(p[0]>220 && p[1]>220 && p[2]>220)++white;
            }
            unsigned char *green=trainer_overlay.pixels+(514*1024+2)*4;
            ok=ok && white<20000 && green[0]==0 && green[1]==202 && green[2]==0 && green[3]==255;
        }
        trainer_overlay_stop();
        printf("TRAINER_PRIVATE_LAYERED_OVERLAY_NO_ACTIVATION=%s\n",ok ? "PASS":"FAIL");
        printf("TRAINER_STANDALONE_INPUT_AND_NO_MULTIPLAYER_DEFAULT=%s\n",ok ? "PASS":"FAIL");fflush(NULL);ExitProcess(ok ? 0:1);
    }
    if(stop) {
        HANDLE event=OpenEventW(EVENT_MODIFY_STATE,FALSE,L"Local\\FH6TrainerStop");
        BOOL sent=event && SetEvent(event);if(event)CloseHandle(event);ExitProcess(sent ? 0:1);
    }
    trainer_application_log();
    HANDLE session=CreateMutexW(NULL,FALSE,L"Local\\FH6TrainerSession");
    DWORD acquired=session ? WaitForSingleObject(session,0):WAIT_FAILED;
    if(acquired!=WAIT_OBJECT_0 && acquired!=WAIT_ABANDONED) {
        puts("TRAINER_REFUSED=another-trainer-is-running");fflush(NULL);
        if(interactive)MessageBoxW(NULL,L"Forza Trainer is already running. Use F6 for its menu or F8 to stop it.",L"Forza Trainer",MB_OK|MB_ICONINFORMATION);
        ExitProcess(1);
    }
    sp_module_route=TRUE;trainer_ui.enabled=TRUE;SetConsoleCtrlHandler(stop_handler,TRUE);
    puts("FORZA_TRAINER standalone=yes server_required=no");fflush(NULL);
    int result=(mode==10 || check || probe) ? trainer_independent_diagnostic(mode,amount):trainer_independent_run();
    ReleaseMutex(session);CloseHandle(session);
    if(result && interactive)MessageBoxW(NULL,L"Start the supported game and enter Horizon Solo free roam, then open Forza Trainer again. Logs are in Local AppData\\ForzaTrainer\\trainer.log.",L"Forza Trainer",MB_OK|MB_ICONINFORMATION);
    ExitProcess(result);
}
