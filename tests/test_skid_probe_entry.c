#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <wchar.h>
typedef wchar_t WCHAR;
typedef int BOOL;
typedef unsigned DWORD;
typedef void *HANDLE;
typedef void *HWND;
#define TRUE 1
#define FALSE 0
#define WAIT_FAILED 99
#define WAIT_OBJECT_0 0
#define WAIT_ABANDONED 1
#define WM_CLOSE 0
#define EVENT_MODIFY_STATE 0
#define SYNCHRONIZE 0
#define FH6_CLIENT_PRODUCTION 1
static const wchar_t *command;
static jmp_buf exited;
static int exit_code,locks,closes,releases,controls,lives;
static unsigned sp_observe_ms,sp_copy_trial_ms;
static BOOL sp_module_route;
static HANDLE sp_launcher_stop;
static int forbidden(void) { assert(!"unsupported mode/API acted");return 0; }
static void ExitProcess(int code) { exit_code=code;longjmp(exited,1); }
#define GetCommandLineW() command
#define FindWindowW(...) (forbidden(),(HWND)0)
#define PostMessageW(...) forbidden()
#define OpenEventW(...) (forbidden(),(HANDLE)0)
#define SetEvent(...) forbidden()
#define CreateEventW(...) (forbidden(),(HANDLE)0)
static DWORD GetEnvironmentVariableW(const WCHAR *name,WCHAR *value,DWORD capacity)
{ (void)name;(void)value;(void)capacity;return forbidden(); }
#define CloseHandle(...) (++closes)
#define CreateMutexW(...) (++locks,(HANDLE)1)
#define WaitForSingleObject(...) WAIT_OBJECT_0
#define SetConsoleCtrlHandler(...) (++controls)
#define ReleaseMutex(...) (++releases)
#define sp_network() forbidden()
#define sp_recover_idle() forbidden()
#define sp_hotkeys() forbidden()
#define sp_windows() forbidden()
static int sp_live(unsigned mode)
{ assert(mode==1 && sp_module_route && sp_observe_ms==15000 && !sp_copy_trial_ms);++lives;return 0; }
#include "client/entry_runtime.h"
static void run(const wchar_t *value,int accepted)
{
    command=value;locks=closes=releases=controls=lives=0;sp_module_route=FALSE;
    if(!setjmp(exited))entry();
    assert(exit_code==(accepted ? 0:2));
    assert(locks==accepted && closes==accepted && releases==accepted && controls==accepted && lives==accepted);
}
int main(void)
{
    run(L"probe.exe --module-observe",1);
    run(L"\"Z:\\--chat-off --stop-test --trainer --network\\probe.exe\" --module-observe",1);
    const wchar_t *bad[]={L"probe.exe --network",L"probe.exe --trainer",L"probe.exe --recover-idle",
        L"probe.exe --stop-test",L"probe.exe --windows",L"probe.exe --chat-off",L"probe.exe --fixture",
        L"probe.exe --module-observe --network",L"probe.exe --module-observe --stop-test"};
    for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);i++)run(bad[i],0);
    puts("SKID_PROBE_ENTRY_REFUSAL_BEFORE_SIDE_EFFECTS=PASS");return 0;
}
