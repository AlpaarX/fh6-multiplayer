/* Bounded graphics-only diagnostic. No car hooks, network, or input hooks. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#define entry unused_native_probe_entry
#include "native/native_probe.c"
#undef entry
#include <stdint.h>
#include <wchar.h>
static volatile LONG stop_requested;
static BOOL foreground(DWORD pid)
{ DWORD actual=0;GetWindowThreadProcessId(GetForegroundWindow(),&actual);return pid==actual; }
#include "session/chat_ui.h"
static DWORD supported_game(void)
{
    HANDLE processes=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(processes==INVALID_HANDLE_VALUE)return 0;
    PROCESSENTRY32W item={.dwSize=sizeof(item)};DWORD pid=0;
    if(Process32FirstW(processes,&item))do {
        if(!lstrcmpiW(item.szExeFile,L"forzahorizon6.exe")) { if(pid) { pid=0;break; }pid=item.th32ProcessID; }
    } while(Process32NextW(processes,&item));
    CloseHandle(processes);if(!pid)return 0;
    HANDLE modules=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(modules==INVALID_HANDLE_VALUE)return 0;
    MODULEENTRY32W module={.dwSize=sizeof(module)};BOOL valid=FALSE;
    if(Module32FirstW(modules,&module))do {
        if(!lstrcmpiW(module.szModule,L"forzahorizon6.exe")) {
            BYTE digest[32];valid=hash_file(module.szExePath,digest) && !memcmp(digest,expected_digest,32);break;
        }
    } while(Module32NextW(modules,&module));
    CloseHandle(modules);return valid ? pid:0;
}
void entry(void)
{
    freopen("recordings/frame-ui-live-probe.log","w",stdout);
    DWORD pid=supported_game();if(!pid) { puts("FRAME_PROBE=unsupported-or-absent-game no_writes=yes");fflush(NULL);ExitProcess(1); }
    chat_ui.game_pid=pid;InitializeCriticalSection(&chat_ui.lock);chat_ui.initialized=TRUE;
    chat_ui.font=CreateFontW(-17,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Arial");
    chat_ui_notice(L"[RENDER TEST] Chat is inside the game frame.",RGB(255,225,70));
    BOOL ok=frame_host_start(pid,TRUE);UINT frames=0,error=0,status=0,trace=0;
    if(ok)for(unsigned i=0;i<200;i++) {
        HWND game=chat_select_game(GetForegroundWindow());RECT area={0};BOOL visible=game && chat_game_rect(game,&area);
        chat_ui.players=i>=100 && i<150;
        chat_ui.tag_valid=TRUE;chat_ui.tag_at=GetTickCount64();chat_ui.tag_x=.5f;chat_ui.tag_y=.5f;chat_ui.remote_present=TRUE;
        lstrcpyW(chat_ui.local_name,L"Graphics test");lstrcpyW(chat_ui.remote_name,L"Name label test");chat_ui.local_id=1;chat_ui.remote_id=2;
        frame_host_tick(game,visible,area);Sleep(50);
    }
    if(frame_host.view && frame_ui_lock(frame_host.mutex,1000)) { frames=frame_host.view->frames;error=frame_host.view->error;status=frame_host.view->status;trace=frame_host.view->reserved;ReleaseMutex(frame_host.mutex); }
    frame_host_stop();DeleteObject(chat_ui.font);DeleteCriticalSection(&chat_ui.lock);
    HANDLE process=OpenProcess(SYNCHRONIZE,FALSE,pid);BOOL alive=process && WaitForSingleObject(process,3000)==WAIT_TIMEOUT;if(process)CloseHandle(process);
    printf("FRAME_PROBE frames=%u status=%u error=0x%08x trace=0x%x game_alive=%s input_hooks=no car_hooks=no desktop_windows=no result=%s\n",frames,status,error,trace,alive ? "yes":"NO",ok && frames>10 && !error && alive ? "PASS":"FAIL");fflush(NULL);
    ExitProcess(ok && frames>10 && !error && alive ? 0:1);
}
